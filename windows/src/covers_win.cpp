#include "covers_win.h"

#include <windows.h>

#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <set>
#include <thread>

#include "../../stb/stb_image.h"
#include "platform_win.h"
#include "update_win.h"

namespace {
struct Task { uint32_t tid; int kind; };   // 0 official if none kept, 1 official again, 2 the choices
struct Choices { uint32_t titleId = 0; bool done = false; std::vector<std::string> pictures; };
// Never destroyed: the detached worker may still wait on them while the process exits.
struct Shared {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Task> queue;
    std::set<uint32_t> asked;
    std::deque<uint32_t> changed;
    Choices choices;
    bool started = false;
};
Shared& G() { static Shared* s = new Shared(); return *s; }
#define g_mutex G().mutex
#define g_wake G().wake
#define g_queue G().queue
#define g_asked G().asked
#define g_changed G().changed
#define g_choices G().choices
#define g_started G().started

std::string KeptCover(uint32_t tid) {
    char name[40];
    _snprintf(name, sizeof(name) - 1, "covers\\%08X.png", (unsigned)tid); name[sizeof(name) - 1] = 0;
    return plat::CacheFile(name);
}

bool IsPicture(const std::string& bytes) {
    int w = 0, h = 0, comp = 0;
    return bytes.size() >= 64 && stbi_info_from_memory((const unsigned char*)bytes.data(), (int)bytes.size(), &w, &h, &comp) && w > 0 && h > 0;
}

bool Keep(uint32_t tid, const std::string& bytes) {
    if (!IsPicture(bytes)) return false;
    const std::string dir = plat::CacheFile("covers");
    wchar_t wdir[MAX_PATH * 2];
    if (MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, wdir, MAX_PATH * 2)) CreateDirectoryW(wdir, nullptr);
    if (!plat::WriteWholeFile(KeptCover(tid), bytes)) return false;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_changed.push_back(tid);
    return true;
}

std::vector<std::string> FrontUrls(uint32_t tid) {
    char url[64];
    _snprintf(url, sizeof(url) - 1, "https://xboxunity.net/api/Covers/%08X", (unsigned)tid); url[sizeof(url) - 1] = 0;
    std::string json, err;
    return HttpGet(url, json, err) ? CoverFrontUrls(json) : std::vector<std::string>();
}

void Worker() {
    for (;;) {
        Task t;
        {
            std::unique_lock<std::mutex> lock(g_mutex);
            g_wake.wait(lock, [] { return !g_queue.empty(); });
            t = g_queue.front();
            g_queue.pop_front();
        }
        std::string err;
        if (t.kind != 2) {   // no Internet or no entry: the game keeps what it has
            if (t.kind == 0 && plat::FileExists(KeptCover(t.tid))) continue;
            const std::vector<std::string> urls = FrontUrls(t.tid);
            std::string picture;
            if (!urls.empty() && HttpGet(urls[0], picture, err)) Keep(t.tid, picture);
            continue;
        }
        const std::vector<std::string> urls = FrontUrls(t.tid);
        for (size_t i = 0; i < urls.size() && i < 12; i++) {
            std::string picture;
            if (!HttpGet(urls[i], picture, err) || !IsPicture(picture)) continue;
            std::lock_guard<std::mutex> lock(g_mutex);
            if (g_choices.titleId != t.tid) break;   // the user asked for another game meanwhile
            g_choices.pictures.push_back(picture);
        }
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_choices.titleId == t.tid) g_choices.done = true;
    }
}

void Enqueue(const Task& t) {   // g_mutex held
    if (!g_started) { std::thread(Worker).detach(); g_started = true; }
    g_queue.push_back(t);
    g_wake.notify_one();
}
}  // namespace

bool CoverPicturePath(uint32_t titleId, std::string* path) {
    if (!titleId) return false;
    const std::string own = KeptCover(titleId);
    if (!plat::FileExists(own)) return false;
    *path = own;
    return true;
}

void CoverDownload(uint32_t titleId) {
    if (!titleId) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_asked.insert(titleId).second) Enqueue(Task{ titleId, 0 });
}

void CoverDownloadAgain(uint32_t titleId) {
    if (!titleId) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    Enqueue(Task{ titleId, 1 });
}

bool CoverFromFile(uint32_t titleId, const std::string& path) {
    std::string bytes;
    return titleId && plat::ReadWholeFile(path, bytes) && Keep(titleId, bytes);
}

bool CoverTakeChanged(uint32_t* titleId) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_changed.empty()) return false;
    *titleId = g_changed.front();
    g_changed.pop_front();
    return true;
}

void CoverChoicesStart(uint32_t titleId) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_choices = Choices();
    g_choices.titleId = titleId;
    Enqueue(Task{ titleId, 2 });
}

CoverChoicesState CoverChoicesNow() {
    std::lock_guard<std::mutex> lock(g_mutex);
    CoverChoicesState s;
    s.titleId = g_choices.titleId; s.done = g_choices.done; s.count = g_choices.pictures.size();
    return s;
}

bool CoverChoicePicture(size_t index, std::string* bytes) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (index >= g_choices.pictures.size()) return false;
    *bytes = g_choices.pictures[index];
    return true;
}

bool CoverFromChoice(uint32_t titleId, size_t index) {
    std::string bytes;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_choices.titleId != titleId || index >= g_choices.pictures.size()) return false;
        bytes = g_choices.pictures[index];
    }
    return Keep(titleId, bytes);
}
