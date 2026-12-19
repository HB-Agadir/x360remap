#include "xenia_pad_win.h"

#define PSAPI_VERSION 2   // EnumProcessModulesEx = K32EnumProcessModulesEx, in kernel32
#include <psapi.h>

#include <cstdio>
#include <vector>

#include "xenia_games_win.h"

namespace {

std::wstring DllPath(const std::string& dir) {
    std::wstring w = XeniaWide(dir);
    if (!w.empty() && w.back() != L'\\' && w.back() != L'/') w += L'\\';
    return w + L"xinput1_4.dll";
}

bool ReadFileW(const std::wstring& path, std::string& out) {
    out.clear();
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    fclose(f);
    return true;
}

bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

}  // namespace

PadState PadClassify(const std::string& existing, const std::string& ours) {
    if (existing.empty()) return PAD_NONE;
    if (existing == ours) return PAD_CURRENT;
    return existing.find("X360Remap pad") != std::string::npos ? PAD_OLD : PAD_FOREIGN;
}

bool PadNeedsConsent(PadState s) { return s == PAD_NONE || s == PAD_FOREIGN; }

bool PadInstallBytes(const std::string& xeniaDir, const std::string& ours, std::string& err) {
    const std::wstring dll = DllPath(xeniaDir);
    std::string existing;
    ReadFileW(dll, existing);
    const PadState st = PadClassify(existing, ours);
    if (st == PAD_CURRENT) return true;
    if (st == PAD_FOREIGN) {
        std::wstring backup = dll + L".before_x360remap";
        for (int i = 2; Exists(backup) && i <= 9; i++) backup = dll + L".before_x360remap." + std::to_wstring(i);
        if (Exists(backup) || !MoveFileExW(dll.c_str(), backup.c_str(), 0)) {
            err = "cannot keep a copy of the xinput1_4.dll already next to Xenia";
            return false;
        }
    }
    const std::wstring tmp = dll + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) { err = "cannot write in the Xenia folder"; return false; }
    const bool written = fwrite(ours.data(), 1, ours.size(), f) == ours.size();
    fclose(f);
    if (!written || !MoveFileExW(tmp.c_str(), dll.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        err = "cannot replace xinput1_4.dll (is Xenia running?)";
        return false;
    }
    return true;
}

bool ResourceBytes(const wchar_t* name, std::string& out) {
    out.clear();
    HMODULE self = GetModuleHandleW(nullptr);
    HRSRC r = FindResourceW(self, name, MAKEINTRESOURCEW(10) /* RT_RCDATA */);
    HGLOBAL g = r ? LoadResource(self, r) : nullptr;
    const void* p = g ? LockResource(g) : nullptr;
    const DWORD n = r ? SizeofResource(self, r) : 0;
    if (!p || n == 0) return false;
    out.assign((const char*)p, n);
    return true;
}

bool PadOurBytes(std::string& out) { return ResourceBytes(L"X360REMAP_PAD", out); }

PadState PadStateIn(const std::string& xeniaDir) {
    std::string ours, existing;
    PadOurBytes(ours);
    ReadFileW(DllPath(xeniaDir), existing);
    return PadClassify(existing, ours);
}

bool PadInstall(const std::string& xeniaDir, std::string& err) {
    std::string ours;
    if (!PadOurBytes(ours)) { err = "the X360Remap pad is missing from this build of the Studio"; return false; }
    return PadInstallBytes(xeniaDir, ours, err);
}

bool PadLoadedIn(DWORD pid, const std::string& xeniaDir) {
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!h) return false;
    std::vector<HMODULE> mods(1024);
    DWORD bytes = 0;
    bool found = false;
    if (EnumProcessModulesEx(h, mods.data(), (DWORD)(mods.size() * sizeof(HMODULE)), &bytes, LIST_MODULES_ALL)) {
        const std::wstring want = DllPath(xeniaDir);
        const size_t n = bytes / sizeof(HMODULE) < mods.size() ? bytes / sizeof(HMODULE) : mods.size();
        for (size_t i = 0; i < n && !found; i++) {
            wchar_t path[MAX_PATH * 2];
            if (GetModuleFileNameExW(h, mods[i], path, MAX_PATH * 2) && _wcsicmp(path, want.c_str()) == 0) found = true;
        }
    }
    CloseHandle(h);
    return found;
}
