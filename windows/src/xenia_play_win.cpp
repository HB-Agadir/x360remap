#include "xenia_play_win.h"

#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

// The finder's own headers (its copy of camera_learn.h): this file must not include
// ../../X360Remap/camera_learn.h too (see camfinder_win.cpp).
#include "../../../xenia-camera-finder/src/finder.h"
#include "../../../xenia-camera-finder/src/input_screen.h"
#include "../../../xenia-camera-finder/src/overlay.h"
#include "../../../xenia-camera-finder/src/play.h"
#include "../../../xenia-camera-finder/src/session.h"

#include "camfinder_win.h"
#include "pad_profile_win.h"
#include "platform_win.h"
#include "xenia_games_win.h"
#include "xenia_pad_win.h"

#include <tlhelp32.h>

namespace {

std::mutex g_lock;
PlayJobView g_view;
volatile bool g_stop = false;
const int kWaitLimitMs = 120000;

// A crash of the Studio while aiming must not leave Windows without a pointer (review
// 2026-11-23): the loop swaps the system arrow for a blank one. Chained to what was there.
LPTOP_LEVEL_EXCEPTION_FILTER g_prevFilter = nullptr;
std::terminate_handler g_prevTerminate = nullptr;
LONG WINAPI CrashFilter(EXCEPTION_POINTERS* p) {
    SystemParametersInfoW(SPI_SETCURSORS, 0, NULL, 0);
    return g_prevFilter ? g_prevFilter(p) : EXCEPTION_CONTINUE_SEARCH;
}
void CrashTerminate() {
    SystemParametersInfoW(SPI_SETCURSORS, 0, NULL, 0);
    if (g_prevTerminate) g_prevTerminate();
    abort();
}
void InstallCrashGuard() {
    static std::once_flag once;
    std::call_once(once, [] {
        g_prevFilter = SetUnhandledExceptionFilter(CrashFilter);
        g_prevTerminate = std::set_terminate(CrashTerminate);
    });
}

// A Xenia process by its usual names, even before a game runs (no guest memory needed).
DWORD RunningXeniaPid() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    DWORD pid = 0;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"xenia_canary.exe") == 0 || _wcsicmp(pe.szExeFile, L"xenia_canary_mousehook.exe") == 0 ||
                _wcsicmp(pe.szExeFile, L"xenia.exe") == 0) pid = pe.th32ProcessID;
        } while (!pid && Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

void SetState(PlayJobState s) { std::lock_guard<std::mutex> l(g_lock); g_view.state = s; }

void Fail(PlayJobError e, const std::string& note) {
    Log("play in Xenia: FAILED (%d) %s", (int)e, note.c_str());
    std::lock_guard<std::mutex> l(g_lock);
    g_view.state = PLAYJOB_FAILED;
    g_view.error = e;
    g_view.note = note;
}

void OnStatus(const PlayStatus& s, void*) {
    std::lock_guard<std::mutex> l(g_lock);
    g_view.aimOn = s.aimOn;
    g_view.resolved = s.resolved;
    g_view.invert = s.invert;
    g_view.sens = s.sens;
}

std::string Narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

std::string FolderOf(const std::string& path) {
    const size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}

// Folder of the running Xenia (it may not be the one chosen on the page).
std::string ProcessFolder(DWORD pid) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return std::string();
    wchar_t path[MAX_PATH * 2];
    DWORD n = MAX_PATH * 2;
    const bool ok = QueryFullProcessImageNameW(h, 0, path, &n) != 0;
    CloseHandle(h);
    return ok ? FolderOf(Narrow(std::wstring(path, n))) : std::string();
}

void Job(std::string exe, std::string game, uint32_t wanted, std::string padProfile) {
    CamFinderLogOpen();
    Log("--- X360Remap Studio, play in Xenia: %s (title %08X)", game.c_str(), (unsigned)wanted);

    // Xenia already running (started by hand): take it as it is. Found by name, not by
    // attaching: an idle Xenia may not have its guest memory yet.
    HANDLE launched = nullptr;            // the Xenia we wait on: ours, or the one already there
    if (const DWORD pid = RunningXeniaPid()) {
        Log("play in Xenia: Xenia already running (pid %lu), attaching", (unsigned long)pid);
        launched = OpenProcess(SYNCHRONIZE, FALSE, pid);
        const std::string dir = ProcessFolder(pid);
        std::string err;
        if (!dir.empty() && !WritePadProfile(dir, padProfile, err)) Log("play in Xenia: profile not written: %s", err.c_str());
        std::lock_guard<std::mutex> l(g_lock);
        g_view.attachedOnly = true;
        g_view.xeniaDir = dir;
    }
    if (!XeniaPlayView().attachedOnly) {
        if (exe.empty() || GetFileAttributesW(XeniaWide(exe).c_str()) == INVALID_FILE_ATTRIBUTES) {
            Fail(PLAYERR_NO_XENIA, exe);
            return;
        }
        const std::string dir = FolderOf(exe);
        if (PadStateIn(dir) != PAD_CURRENT) {
            std::string err;
            if (!PadInstall(dir, err)) { Fail(PLAYERR_PAD, err); return; }
            Log("play in Xenia: X360Remap pad written next to Xenia");
        }
        {
            std::string err;
            if (!WritePadProfile(dir, padProfile, err)) Log("play in Xenia: profile not written: %s", err.c_str());
            std::lock_guard<std::mutex> l(g_lock);
            g_view.xeniaDir = dir;
        }
        std::wstring cmd = XeniaCommandLine(XeniaWide(exe), XeniaWide(game));
        STARTUPINFOW si;
        PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof(si));
        si.cb = sizeof(si);
        ZeroMemory(&pi, sizeof(pi));
        if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, XeniaWide(dir).c_str(), &si, &pi)) {
            Fail(PLAYERR_LAUNCH, "CreateProcess error " + std::to_string(GetLastError()));
            return;
        }
        CloseHandle(pi.hThread);
        launched = pi.hProcess;
        Log("play in Xenia: started %s", exe.c_str());
    }

    // Wait for the game: the executable readable in guest memory and its Title ID in the window title.
    SetState(PLAYJOB_WAITING);
    const ULONGLONG t0 = GetTickCount64();
    std::unique_ptr<XeniaProcess> x;
    GameInfo g;
    for (;;) {
        if (g_stop) { SetState(PLAYJOB_ENDED); if (launched) CloseHandle(launched); return; }
        if (launched && WaitForSingleObject(launched, 0) == WAIT_OBJECT_0) {
            CloseHandle(launched);
            Fail(PLAYERR_LAUNCH, "Xenia closed");
            return;
        }
        x.reset(new XeniaProcess);
        Finder f(*x);
        std::string err;
        const bool attached = OpenGame(*x, f, &g, &err);
        const PlayWait w = PlayDecideWait(attached, attached ? g.titleId : 0, wanted, (int)(GetTickCount64() - t0), kWaitLimitMs);
        if (w == PLAYWAIT_READY) break;
        if (w == PLAYWAIT_OTHER_GAME) {
            { std::lock_guard<std::mutex> l(g_lock); g_view.runningTitle = g.titleId; }
            if (launched) CloseHandle(launched);
            Fail(PLAYERR_OTHER_GAME, g.name);
            return;
        }
        if (w == PLAYWAIT_TIMEOUT) { if (launched) CloseHandle(launched); Fail(PLAYERR_TIMEOUT, err); return; }
        Sleep(500);
    }
    if (launched) CloseHandle(launched);

    // All lines, as the command line does: learned first (the user's own), then built in.
    const std::vector<LearnedCamera> lines = LoadLines(plat::WorkFile("camera_addresses.txt"));
    const LearnedCamera* e = PlayPickLine(g, lines);
    const bool pad = PadLoadedIn(x->Pid(), ProcessFolder(x->Pid()));
    Log("play in Xenia: \"%s\" title %08X build %08X, camera %s, X360Remap pad %s", g.name.c_str(), g.titleId, g.stamp,
        e ? "yes" : "none", pad ? "loaded" : "NOT loaded");
    {
        std::lock_guard<std::mutex> l(g_lock);
        g_view.state = PLAYJOB_PLAYING;
        g_view.gameName = g.name;
        g_view.runningTitle = g.titleId;
        g_view.hasCamera = e != nullptr;
        g_view.padLoaded = pad;
    }
    FocusWindow(x->Window());
    OverlayStart();
    OverlayClear();
    OverlaySet(0, "X360REMAP STUDIO   " + g.name);
    if (e) {
        PlayOptions o;
        o.settingsPath = plat::DataDir() + "play_settings.txt";
        o.triggerKeys = !pad;           // the X360Remap pad gives the triggers; without it, Xenia's keyboard keys
        o.keysOnlyInXenia = true;       // F5, F6... stay free in the Studio and elsewhere
        o.stop = &g_stop;
        RunPlayLoop(*x, g, *e, o, OnStatus, nullptr);
    } else {
        OverlaySet(1, "No direct aim for this game yet: Find the camera in X360Remap Studio");
        while (x->Alive() && !g_stop) Sleep(200);
    }
    OverlayStop();
    Log("play in Xenia: ended");
    SetState(PLAYJOB_ENDED);
}

}  // namespace

void XeniaPlayStart(const std::string& xeniaExe, const std::string& gamePath, uint32_t titleId, const std::string& padProfile) {
    InstallCrashGuard();
    {
        std::lock_guard<std::mutex> l(g_lock);
        if (g_view.state == PLAYJOB_STARTING || g_view.state == PLAYJOB_WAITING || g_view.state == PLAYJOB_PLAYING) return;
        g_view = PlayJobView();
        g_view.state = PLAYJOB_STARTING;
    }
    g_stop = false;
    std::thread(Job, xeniaExe, gamePath, titleId, padProfile).detach();
}

void XeniaPlayStop() { g_stop = true; }

bool XeniaPlayBusy() {
    std::lock_guard<std::mutex> l(g_lock);
    return g_view.state == PLAYJOB_STARTING || g_view.state == PLAYJOB_WAITING || g_view.state == PLAYJOB_PLAYING;
}

PlayJobView XeniaPlayView() {
    std::lock_guard<std::mutex> l(g_lock);
    return g_view;
}

void XeniaPlayDemo(const char* which) {
    std::lock_guard<std::mutex> l(g_lock);
    g_view = PlayJobView();
    g_view.gameName = "Metro 2033";
    g_view.runningTitle = 0x54510842;
    if (strcmp(which, "waiting") == 0) {
        g_view.state = PLAYJOB_WAITING;
    } else if (strcmp(which, "attached") == 0) {
        g_view.state = PLAYJOB_WAITING; g_view.attachedOnly = true;
    } else if (strcmp(which, "playing") == 0) {
        g_view.state = PLAYJOB_PLAYING; g_view.hasCamera = true; g_view.padLoaded = true; g_view.resolved = true; g_view.sens = 1500;
    } else if (strcmp(which, "nocamera") == 0) {
        g_view.state = PLAYJOB_PLAYING; g_view.attachedOnly = true;
    } else if (strcmp(which, "failed") == 0) {
        g_view.state = PLAYJOB_FAILED; g_view.error = PLAYERR_PAD; g_view.note = "cannot replace xinput1_4.dll (is Xenia running?)";
    }
}

void XeniaPlayShutdown() {
    if (!XeniaPlayBusy()) return;
    XeniaPlayStop();
    for (int i = 0; i < 50 && XeniaPlayBusy(); i++) Sleep(100);
    // The loop restores the pointer on its way out; if it did not end in time, do it here.
    SystemParametersInfoW(SPI_SETCURSORS, 0, NULL, 0);
}
