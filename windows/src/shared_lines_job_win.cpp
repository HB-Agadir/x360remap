#include "shared_lines_job_win.h"

#include <windows.h>
#include <bcrypt.h>
#include <condition_variable>
#include <ctime>
#include <deque>
#include <mutex>
#include <thread>

#include "../../X360Remap/camera_learn.h"
#include "game_tools_win.h"
#include "platform_win.h"
#include "update_win.h"

#pragma comment(lib, "bcrypt.lib")

namespace {

struct Job { bool fetch; uint32_t title; SharedPlatform p; bool works; std::string key, name; };

std::mutex g_lock;                 // everything below
std::condition_variable g_wake;
std::deque<Job> g_jobs;
std::vector<SharedCacheGame> g_cache, g_done;   // g_done: fetched, not yet installed by the UI thread
SharedState g_state;
bool g_loaded = false, g_stop = false, g_offline = false;
std::thread g_thread;
uint64_t g_seenStamp = ~0ull;

bool MaySend() { return plat::Settings().shareLines == 1; }

uint64_t Now() { return (uint64_t)time(nullptr); }
std::string StatePath() { return plat::DataDir() + "shared_lines.txt"; }

void SaveStateLocked() { plat::WriteWholeFile(StatePath(), FormatSharedState(g_state)); }
void SaveCacheLocked() { plat::WriteWholeFile(plat::CacheFile("shared_cam_cache.txt"), FormatSharedCache(g_cache)); }

void LoadLocked() {
    if (g_loaded) return;
    g_loaded = true;
    std::string text;
    if (plat::ReadWholeFile(StatePath(), text)) g_state = ParseSharedState(text);
    if (g_state.id.size() != 32) {
        unsigned char b[16];
        if (BCryptGenRandom(nullptr, b, sizeof(b), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0) {
            char hex[33];
            for (int i = 0; i < 16; i++) sprintf(hex + 2 * i, "%02x", b[i]);
            g_state.id = hex;
            SaveStateLocked();
        }
    }
    if (plat::ReadWholeFile(plat::CacheFile("shared_cam_cache.txt"), text)) g_cache = ParseSharedCache(text);
}

void Store(std::vector<SharedCacheGame>& v, const SharedCacheGame& g) {
    for (size_t i = 0; i < v.size(); i++)
        if (v[i].title == g.title && v[i].platform == g.platform) { v[i] = g; return; }
    v.push_back(g);
}

void Run() {
    for (;;) {
        Job j;
        std::string id;
        {
            std::unique_lock<std::mutex> l(g_lock);
            g_wake.wait(l, [] { return g_stop || !g_jobs.empty(); });
            if (g_stop) return;
            j = g_jobs.front();
            g_jobs.pop_front();
            id = g_state.id;
        }
        std::string body, err;
        if (j.fetch) {
            char url[160];
            _snprintf(url, sizeof(url) - 1, "%s?title=%08X&platform=%s", kSharedUrl, (unsigned)j.title, SharedPlatformName(j.p));
            url[sizeof(url) - 1] = 0;
            if (!HttpGet(url, body, err)) { plat::Log("shared lines: fetch %08X %s failed: %s", (unsigned)j.title, SharedPlatformName(j.p), err.c_str()); continue; }
            if (body.compare(0, 2, "ok") != 0) { plat::Log("shared lines: fetch %08X: not a store answer", (unsigned)j.title); continue; }
            SharedCacheGame g;
            g.title = j.title; g.platform = j.p; g.when = Now(); g.entries = ParseSharedAnswer(body);
            std::lock_guard<std::mutex> l(g_lock);
            Store(g_cache, g);
            Store(g_done, g);
            SaveCacheLocked();
        } else {
            if (id.empty()) continue;
            if (!HttpPostText(kSharedUrl, SharedPostBody(j.p, id, j.works, j.key, j.name), err)) {
                plat::Log("shared lines: send failed: %s", err.c_str());
                if (err != "HTTP 400") continue;   // tried again at the next start; 400 = refused for good
            }
            std::lock_guard<std::mutex> l(g_lock);
            SharedMark(j.works ? g_state.worked : g_state.sent, j.p, j.key);
            SaveStateLocked();
        }
    }
}

void QueueLocked(const Job& j) {
    if (g_offline) return;
    if (!g_thread.joinable()) g_thread = std::thread(Run);
    g_jobs.push_back(j);
    g_wake.notify_one();
}

std::vector<std::string> FileLines(SharedPlatform p) {
    std::string text;
    plat::ReadWholeFile(plat::WorkFile(p == SHARED_XENIA ? "xenia_camera_lines.txt" : "camera_addresses.txt"), text);
    std::vector<std::string> out;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string l = text.substr(start, end - start);
        if (!l.empty() && l[l.size() - 1] == '\r') l.erase(l.size() - 1);
        out.push_back(l);
        start = end + 1;
    }
    return out;
}

// The player's own lines in both files, each sent once as "found". A console line that is also in
// the Xenia file is a Xenia line brought back by Receive. Lines installed from the shared store are
// marked sent when installed, so they never count as the player's find.
void QueueOwnLinesLocked() {
    const std::vector<SharedOwn> own = SharedOwnLines(FileLines(SHARED_CONSOLE), FileLines(SHARED_XENIA));
    for (size_t i = 0; i < own.size(); i++) {
        if (!SharedShouldSend(g_state, own[i].platform, own[i].key, false)) continue;
        bool queued = false;
        for (size_t k = 0; k < g_jobs.size() && !queued; k++) queued = !g_jobs[k].fetch && g_jobs[k].p == own[i].platform && g_jobs[k].key == own[i].key;
        if (queued) continue;
        Job j;
        j.fetch = false; j.p = own[i].platform; j.works = false; j.title = 0; j.key = own[i].key; j.name = own[i].name;
        QueueLocked(j);
    }
}

// Marked "sent" first: a shared line is not the player's own find. The import (which refreshes
// the model) runs without the lock.
bool Install(SharedPlatform p, uint32_t title, const SharedEntry& e, bool tried, std::string& err) {
    {
        std::lock_guard<std::mutex> l(g_lock);
        LoadLocked();
        SharedMark(g_state.sent, p, e.key);
        if (tried) SharedMark(g_state.tried, p, e.key);
        LearnedCamera build;
        if (CamParseLine(e.key.c_str(), &build)) {   // keep the player's line it replaces, to put it back
            const std::vector<std::string> mine = FileLines(p);
            for (size_t i = 0; i < mine.size(); i++) {
                LearnedCamera c;
                std::string k, n; uint32_t t;
                if (CamParseLine(mine[i].c_str(), &c) && CamSameBuild(c, build) && SharedLineKey(mine[i], k, n, t) && k != e.key
                    && !SharedHas(g_state.tried, p, k))
                    SharedKeep(g_state, p, mine[i]);
            }
        }
        SaveStateLocked();
    }
    return ImportCameraLines(e.name.empty() ? e.key : e.key + " " + e.name, title, err, p) > 0;
}

}  // namespace

void SharedLinesWorks(SharedPlatform p, const std::string& key) {
    if (!MaySend()) return;
    std::lock_guard<std::mutex> l(g_lock);
    LoadLocked();
    if (!SharedShouldSend(g_state, p, key, true)) return;
    Job j;
    j.fetch = false; j.p = p; j.works = true; j.title = 0; j.key = key;
    QueueLocked(j);
}

void SharedLinesWant(uint32_t titleId) {
    if (!titleId || plat::Settings().shareLines == 0) return;
    std::lock_guard<std::mutex> l(g_lock);
    LoadLocked();
    for (int w = 0; w < 2; w++) {
        const SharedPlatform p = w ? SHARED_XENIA : SHARED_CONSOLE;
        bool fresh = false, queued = false;
        for (size_t i = 0; i < g_cache.size(); i++)
            if (g_cache[i].title == titleId && g_cache[i].platform == p) fresh = SharedCacheFresh(g_cache[i].when, Now());
        for (size_t i = 0; i < g_jobs.size() && !queued; i++) queued = g_jobs[i].fetch && g_jobs[i].title == titleId && g_jobs[i].p == p;
        if (fresh || queued) continue;
        Job j;
        j.fetch = true; j.p = p; j.works = false; j.title = titleId;
        QueueLocked(j);
    }
}

std::vector<SharedEntry> SharedLinesFor(uint32_t titleId, SharedPlatform p, bool* fresh) {
    std::lock_guard<std::mutex> l(g_lock);
    LoadLocked();
    if (fresh) *fresh = false;
    for (size_t i = 0; i < g_cache.size(); i++)
        if (g_cache[i].title == titleId && g_cache[i].platform == p) {
            if (fresh) *fresh = SharedCacheFresh(g_cache[i].when, Now());
            return g_cache[i].entries;
        }
    return std::vector<SharedEntry>();
}

bool SharedTried(SharedPlatform p, const std::string& key) {
    std::lock_guard<std::mutex> l(g_lock);
    LoadLocked();
    return SharedHas(g_state.tried, p, key);
}

bool SharedWorked(SharedPlatform p, const std::string& key) {
    std::lock_guard<std::mutex> l(g_lock);
    LoadLocked();
    return SharedHas(g_state.worked, p, key);
}

bool SharedLinesTry(SharedPlatform p, uint32_t titleId, const SharedEntry& e, std::string& err) {
    return Install(p, titleId, e, true, err);
}

void SharedLinesPump() {
    std::vector<SharedCacheGame> done;
    {
        std::lock_guard<std::mutex> l(g_lock);
        LoadLocked();
        if (MaySend()) {
            const uint64_t stamp = CameraFilesStamp();   // a find, a Receive, a removal: send what is new
            if (stamp != g_seenStamp) { g_seenStamp = stamp; QueueOwnLinesLocked(); }
        } else {
            g_seenStamp = ~0ull;   // a later yes sends the lines found meanwhile
            for (size_t i = g_jobs.size(); i-- > 0;)
                if (!g_jobs[i].fetch) g_jobs.erase(g_jobs.begin() + i);   // yes changed to no: nothing more leaves
        }
        done.swap(g_done);
    }
    for (size_t i = 0; i < done.size(); i++) {
        const std::vector<std::string> add = SharedToInstall(FileLines(done[i].platform), done[i].entries);
        for (size_t k = 0; k < add.size(); k++) {
            SharedEntry e;
            uint32_t tid = 0;
            if (!SharedLineKey(add[k], e.key, e.name, tid) || tid != done[i].title) continue;
            std::string err;
            if (Install(done[i].platform, tid, e, false, err))
                plat::Log("shared lines: confirmed line installed for %08X (%s)", (unsigned)tid, SharedPlatformName(done[i].platform));
        }
    }
}

void SharedLinesShutdown() {
    {
        std::lock_guard<std::mutex> l(g_lock);
        g_stop = true;
    }
    g_wake.notify_all();
    if (g_thread.joinable()) g_thread.detach();   // a request may be waiting on the network: do not block the exit
}

bool SharedLinesOffline() {
    std::lock_guard<std::mutex> l(g_lock);
    return g_offline;
}

void SharedLinesSetOffline(bool offline) {
    std::lock_guard<std::mutex> l(g_lock);
    g_offline = offline;
}

std::string SharedKeptLine(SharedPlatform p, const std::string& sharedKey) {
    LearnedCamera build;
    if (!CamParseLine(sharedKey.c_str(), &build)) return std::string();
    std::lock_guard<std::mutex> l(g_lock);
    LoadLocked();
    return SharedKeptFor(g_state, p, build);
}

bool SharedLinesBack(SharedPlatform p, uint32_t titleId, const std::string& keptLine, std::string& err) {
    return ImportCameraLines(keptLine, titleId, err, p) > 0;   // same build: replaces the shared line in place
}
