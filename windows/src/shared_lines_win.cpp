#include "shared_lines_win.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../../X360Remap/camera_learn.h"

const char* SharedPlatformName(SharedPlatform p) { return p == SHARED_CONSOLE ? "console" : "xenia"; }

bool CamSameBuild(const LearnedCamera& a, const LearnedCamera& b) {
    return a.titleId == b.titleId && a.timeStamp == b.timeStamp && a.imageSize == b.imageSize && a.version == b.version;
}

bool SharedLineKey(const std::string& line, std::string& key, std::string& name, uint32_t& titleId) {
    LearnedCamera cam;
    if (!CamParseLine(line.c_str(), &cam)) return false;
    name = cam.name;
    cam.name[0] = 0;
    char buf[256];
    if (CamFormatLine(cam, buf, sizeof(buf)) <= 0) return false;
    key = buf;
    while (!key.empty() && (key[key.size() - 1] == ' ' || key[key.size() - 1] == '\n' || key[key.size() - 1] == '\r'))
        key.erase(key.size() - 1);
    titleId = cam.titleId;
    return true;
}

std::vector<SharedEntry> ParseSharedAnswer(const std::string& body) {
    std::vector<SharedEntry> out;
    size_t start = 0;
    bool first = true;
    while (start < body.size()) {
        size_t end = body.find('\n', start);
        if (end == std::string::npos) end = body.size();
        std::string l = body.substr(start, end - start);
        start = end + 1;
        if (!l.empty() && l[l.size() - 1] == '\r') l.erase(l.size() - 1);
        if (first) { if (l != "ok") return std::vector<SharedEntry>(); first = false; continue; }
        if (l.empty()) continue;
        const size_t sp = l.find(' '), bar = l.find(" | ");
        if (sp == std::string::npos || bar == std::string::npos || bar < sp) continue;
        char* endp = nullptr;
        const long n = strtol(l.c_str(), &endp, 10);
        if (endp != l.c_str() + sp || n <= 0) continue;
        SharedEntry e;
        e.players = (int)n;
        e.key = l.substr(sp + 1, bar - sp - 1);
        e.name = l.substr(bar + 3);
        LearnedCamera cam;
        if (!CamParseLine(e.key.c_str(), &cam)) continue;   // never install what the parser refuses
        out.push_back(e);
    }
    return out;
}

std::string SharedPostBody(SharedPlatform p, const std::string& id, bool works, const std::string& key, const std::string& name) {
    return std::string("x360remap-cam 1\nplatform ") + SharedPlatformName(p) + "\nid " + id + "\nwhy " + (works ? "works" : "found") +
           "\nkey " + key + "\nname " + name + "\n";
}

std::vector<std::string> SharedToInstall(const std::vector<std::string>& local, const std::vector<SharedEntry>& shared) {
    std::vector<LearnedCamera> have;
    for (size_t i = 0; i < local.size(); i++) {
        LearnedCamera c;
        if (CamParseLine(local[i].c_str(), &c)) have.push_back(c);
    }
    std::vector<LearnedCamera> pickedCam;
    std::vector<const SharedEntry*> picked;
    for (size_t i = 0; i < shared.size(); i++) {
        const SharedEntry& e = shared[i];
        LearnedCamera c;
        if (e.players < kConfirmPlayers || !CamParseLine(e.key.c_str(), &c)) continue;
        bool skip = false;
        for (size_t j = 0; j < have.size() && !skip; j++) skip = CamSameBuild(have[j], c);
        if (skip) continue;
        size_t j = 0;
        for (; j < pickedCam.size() && !CamSameBuild(pickedCam[j], c); j++) {}
        if (j == pickedCam.size()) { pickedCam.push_back(c); picked.push_back(&e); }
        else if (e.players > picked[j]->players) picked[j] = &e;
    }
    std::vector<std::string> out;
    for (size_t i = 0; i < picked.size(); i++)
        out.push_back(picked[i]->name.empty() ? picked[i]->key : picked[i]->key + " " + picked[i]->name);
    return out;
}

std::vector<std::string> XeniaFindsFromLog(const std::string& logText) {
    std::vector<std::string> keys;
    size_t pos = 0;
    while ((pos = logText.find("RESULT: ", pos)) != std::string::npos) {
        pos += 8;
        size_t end = logText.find('\n', pos);
        if (end == std::string::npos) end = logText.size();
        std::string key, name; uint32_t tid;
        if (SharedLineKey(logText.substr(pos, end - pos), key, name, tid)) {
            bool dup = false;
            for (size_t i = 0; i < keys.size() && !dup; i++) dup = keys[i] == key;
            if (!dup) keys.push_back(key);
        }
        pos = end;
    }
    return keys;
}

static bool KeyIn(const std::string& line, const std::vector<std::string>& keys) {
    std::string key, name; uint32_t tid;
    if (!SharedLineKey(line, key, name, tid)) return false;
    for (size_t i = 0; i < keys.size(); i++) if (keys[i] == key) return true;
    return false;
}

int MigrateXeniaFinds(std::vector<std::string>& console, std::vector<std::string>& xenia, const std::vector<std::string>& finds) {
    std::vector<std::string> keep, xeniaKeys;
    for (size_t i = 0; i < xenia.size(); i++) {
        std::string key, name; uint32_t tid;
        if (SharedLineKey(xenia[i], key, name, tid)) xeniaKeys.push_back(key);
    }
    int moved = 0;
    for (size_t i = 0; i < console.size(); i++) {
        if (!KeyIn(console[i], finds)) { keep.push_back(console[i]); continue; }
        moved++;
        if (!KeyIn(console[i], xeniaKeys)) {
            xenia.push_back(console[i]);
            std::string key, name; uint32_t tid;
            SharedLineKey(console[i], key, name, tid);
            xeniaKeys.push_back(key);
        }
    }
    console.swap(keep);
    return moved;
}

static std::string Entry(SharedPlatform p, const std::string& key) { return std::string(SharedPlatformName(p)) + " " + key; }
void SharedMark(std::set<std::string>& set, SharedPlatform p, const std::string& key) { set.insert(Entry(p, key)); }
bool SharedHas(const std::set<std::string>& set, SharedPlatform p, const std::string& key) { return set.count(Entry(p, key)) != 0; }

static std::vector<std::string> Lines(const std::string& text) {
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

SharedState ParseSharedState(const std::string& text) {
    SharedState s;
    const std::vector<std::string> ls = Lines(text);
    for (size_t i = 0; i < ls.size(); i++) {
        const std::string& l = ls[i];
        const size_t sp = l.find(' ');
        if (sp == std::string::npos) continue;
        const std::string tag = l.substr(0, sp), rest = l.substr(sp + 1);
        if (tag == "id") s.id = rest;
        else if (tag == "sent") s.sent.insert(rest);
        else if (tag == "tried") s.tried.insert(rest);
        else if (tag == "worked") s.worked.insert(rest);
        else if (tag == "kept") s.kept.insert(rest);
    }
    return s;
}

std::string FormatSharedState(const SharedState& s) {
    std::string out = "# X360Remap Studio: shared camera lines (spec 2026-12-16). Delete to start over.\n";
    if (!s.id.empty()) out += "id " + s.id + "\n";
    const struct { const char* tag; const std::set<std::string>* set; } sets[4] = { { "sent", &s.sent }, { "tried", &s.tried }, { "worked", &s.worked }, { "kept", &s.kept } };
    for (int k = 0; k < 4; k++)
        for (std::set<std::string>::const_iterator it = sets[k].set->begin(); it != sets[k].set->end(); ++it)
            out += std::string(sets[k].tag) + " " + *it + "\n";
    return out;
}

bool SharedShouldSend(const SharedState& s, SharedPlatform p, const std::string& key, bool works) {
    return !SharedHas(works ? s.worked : s.sent, p, key);
}

std::vector<SharedCacheGame> ParseSharedCache(const std::string& text) {
    std::vector<SharedCacheGame> out;
    const std::vector<std::string> ls = Lines(text);
    std::string block;
    bool open = false;
    for (size_t i = 0; i <= ls.size(); i++) {
        const bool head = i < ls.size() && ls[i].compare(0, 5, "game ") == 0;
        if ((head || i == ls.size()) && open) { out.back().entries = ParseSharedAnswer(block); open = false; }
        if (i == ls.size()) break;
        if (!head) { if (open) block += ls[i] + "\n"; continue; }
        char plat[16] = "";
        unsigned title = 0;
        unsigned long long when = 0;
        if (sscanf(ls[i].c_str() + 5, "%8x %15s %llu", &title, plat, &when) != 3) continue;
        const std::string pl = plat;
        if (pl != "xenia" && pl != "console") continue;
        SharedCacheGame g;
        g.title = title; g.platform = pl == "console" ? SHARED_CONSOLE : SHARED_XENIA; g.when = when;
        out.push_back(g);
        block = "ok\n";
        open = true;
    }
    return out;
}

std::string FormatSharedCache(const std::vector<SharedCacheGame>& games) {
    std::string out;
    char head[64];
    for (size_t i = 0; i < games.size(); i++) {
        _snprintf(head, sizeof(head) - 1, "game %08X %s %llu\n", (unsigned)games[i].title, SharedPlatformName(games[i].platform),
                  (unsigned long long)games[i].when);
        head[sizeof(head) - 1] = 0;
        out += head;
        for (size_t k = 0; k < games[i].entries.size(); k++) {
            char n[16];
            _snprintf(n, sizeof(n) - 1, "%d ", games[i].entries[k].players);
            n[sizeof(n) - 1] = 0;
            out += n + games[i].entries[k].key + " | " + games[i].entries[k].name + "\n";
        }
    }
    return out;
}

bool SharedCacheFresh(uint64_t when, uint64_t now) { return now >= when && now - when < 86400; }

void SharedKeep(SharedState& s, SharedPlatform p, const std::string& line) { s.kept.insert(Entry(p, line)); }

std::string SharedKeptFor(const SharedState& s, SharedPlatform p, const LearnedCamera& build) {
    const std::string pre = std::string(SharedPlatformName(p)) + " ";
    for (std::set<std::string>::const_iterator it = s.kept.begin(); it != s.kept.end(); ++it) {
        if (it->compare(0, pre.size(), pre) != 0) continue;
        LearnedCamera c;
        const std::string line = it->substr(pre.size());
        if (CamParseLine(line.c_str(), &c) && CamSameBuild(c, build)) return line;
    }
    return std::string();
}

std::vector<SharedOwn> SharedOwnLines(const std::vector<std::string>& console, const std::vector<std::string>& xenia) {
    std::vector<SharedOwn> out;
    std::vector<std::string> xkeys;
    for (size_t i = 0; i < xenia.size(); i++) {
        SharedOwn o; uint32_t t;
        o.platform = SHARED_XENIA;
        if (!SharedLineKey(xenia[i], o.key, o.name, t)) continue;
        xkeys.push_back(o.key);
        out.push_back(o);
    }
    for (size_t i = 0; i < console.size(); i++) {
        SharedOwn o; uint32_t t;
        o.platform = SHARED_CONSOLE;
        if (!SharedLineKey(console[i], o.key, o.name, t)) continue;
        bool inXenia = false;
        for (size_t k = 0; k < xkeys.size() && !inXenia; k++) inXenia = xkeys[k] == o.key;
        if (!inXenia) out.push_back(o);
    }
    return out;
}

SharedRow SharedRowFor(bool matchesLocal, bool tried, bool worked, int players, bool otherSameBuild) {
    const bool confirmed = players >= kConfirmPlayers;
    if (matchesLocal && !tried) return confirmed ? ROW_MINE_CONFIRMED : ROW_MINE;
    if (confirmed) return (!matchesLocal && otherSameBuild) ? ROW_OTHER_EXISTS : ROW_CONFIRMED;
    if (worked) return ROW_TEST_DONE;
    return matchesLocal ? ROW_TEST_WORKS : ROW_TEST_TRY;
}
