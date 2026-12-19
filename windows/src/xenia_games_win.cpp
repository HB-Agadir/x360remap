#include "xenia_games_win.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#pragma comment(lib, "shell32.lib")   // SHGetFolderPathW: Documents, even when moved (OneDrive)

namespace {

std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
    return s.substr(a, b - a);
}

// A TOML string: 'literal' (no escapes) or "basic" (\\ \" \t \n \r). An unterminated
// string gives "" (the entry is then skipped); anything else is returned as it is.
std::string TomlValue(const std::string& v) {
    if (!v.empty() && v[0] == '\'') {
        const size_t end = v.find('\'', 1);
        return end == std::string::npos ? std::string() : v.substr(1, end - 1);
    }
    if (!v.empty() && v[0] == '"') {
        std::string out;
        for (size_t i = 1; i < v.size(); i++) {
            const char c = v[i];
            if (c == '"') return out;
            if (c == '\\' && i + 1 < v.size()) {
                const char n = v[++i];
                out += n == 'n' ? '\n' : n == 't' ? '\t' : n == 'r' ? '\r' : n;
                continue;
            }
            out += c;
        }
        return std::string();
    }
    return v;
}

uint32_t Be32(const uint8_t* p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
uint32_t Le32(const uint8_t* p) { return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0]; }

const uint32_t kSector = 2048;

bool ReadAt(FILE* f, long long at, void* out, size_t n) {
    return _fseeki64(f, at, SEEK_SET) == 0 && fread(out, 1, n, f) == n;
}

// default.xex in the root folder of an XDVDFS image (plain, XGD1, XGD2, XGD3).
uint32_t IsoTitleId(FILE* f) {
    static const long long kOffsets[4] = { 0, 0x2080000, 0xFD90000, 0x18300000 };
    for (int i = 0; i < 4; i++) {
        uint8_t vd[28];
        if (!ReadAt(f, kOffsets[i] + 32LL * kSector, vd, sizeof(vd)) || memcmp(vd, "MICROSOFT*XBOX*MEDIA", 20) != 0) continue;
        const uint32_t rootSector = Le32(vd + 20), rootSize = Le32(vd + 24);
        if (rootSize == 0 || rootSize > (16u << 20)) return 0;
        std::vector<uint8_t> t(rootSize);
        if (!ReadAt(f, kOffsets[i] + (long long)rootSector * kSector, t.data(), t.size())) return 0;
        size_t pos = 0;
        while (pos + 14 <= t.size()) {
            if (t[pos] == 0xFF && t[pos + 1] == 0xFF) { pos = (pos / kSector + 1) * kSector; continue; }   // padding
            const uint32_t start = Le32(&t[pos + 4]), length = Le32(&t[pos + 8]);
            const uint8_t attr = t[pos + 12], nlen = t[pos + 13];
            const size_t nameAt = pos + 14;
            pos = (pos + 14 + nlen + 3) & ~(size_t)3;
            if (nameAt + nlen > t.size() || nlen != 11 || (attr & 0x10)) continue;
            if (_strnicmp((const char*)&t[nameAt], "default.xex", 11) != 0) continue;
            std::vector<uint8_t> x(length < 0x10000 ? length : 0x10000);
            if (x.empty() || !ReadAt(f, kOffsets[i] + (long long)start * kSector, x.data(), x.size())) return 0;
            return TitleIdFromXex(x.data(), x.size());
        }
        return 0;
    }
    return 0;
}

std::string FolderOf(const std::string& path) {
    const size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}

bool ReadText(const std::wstring& path, std::string& out) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    char buf[4096];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0 && out.size() < (4u << 20)) out.append(buf, n);
    fclose(f);
    return true;
}

}  // namespace

std::vector<XeniaGame> ParseRecentToml(const std::string& text) {
    std::vector<XeniaGame> out;
    XeniaGame cur;
    bool inEntry = false;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        const std::string line = Trim(text.substr(pos, end - pos));
        pos = end + 1;
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[') {
            if (inEntry && !cur.path.empty()) out.push_back(cur);
            cur = XeniaGame();
            inEntry = line.size() >= 3 && line[1] != '[' && line.back() == ']';
            continue;
        }
        if (!inEntry) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = Trim(line.substr(0, eq)), val = TomlValue(Trim(line.substr(eq + 1)));
        if (key == "path") cur.path = val;
        else if (key == "title_name") cur.name = val;
        else if (key == "last_run_time") cur.lastRun = _atoi64(val.c_str());
    }
    if (inEntry && !cur.path.empty()) out.push_back(cur);
    return out;
}

uint32_t TitleIdFromXex(const uint8_t* d, size_t n) {
    if (!d || n < 0x18 || memcmp(d, "XEX2", 4) != 0) return 0;
    const uint32_t count = Be32(d + 0x14);
    if (count > (n - 0x18) / 8) return 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t* h = d + 0x18 + 8 * (size_t)i;
        if (Be32(h) != 0x00040006) continue;
        const uint32_t off = Be32(h + 4);
        if (off > n || n - off < 0x10) return 0;
        return Be32(d + off + 0x0C);
    }
    return 0;
}

bool StfsGameInfo(const uint8_t* d, size_t n, uint32_t* titleId, std::string* name) {
    if (!d || n < 0x411 + 0x100) return false;
    if (memcmp(d, "LIVE", 4) != 0 && memcmp(d, "PIRS", 4) != 0 && memcmp(d, "CON ", 4) != 0) return false;
    const uint32_t type = Be32(d + 0x344);
    if (type != 0x7000 && type != 0xD0000) return false;   // Games on Demand, Xbox Live Arcade
    *titleId = Be32(d + 0x360);
    std::wstring w;
    for (size_t i = 0; i < 0x80; i++) {
        const wchar_t c = (wchar_t)((d[0x411 + i * 2] << 8) | d[0x411 + i * 2 + 1]);
        if (!c) break;
        w += c;
    }
    name->clear();
    if (!w.empty()) {
        const int k = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        name->resize(k > 0 ? k : 0);
        if (k > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &(*name)[0], k, nullptr, nullptr);
    }
    return true;
}

namespace {
// Title ID, and the package's own name when it has one (GOD / XBLA).
uint32_t ReadGameFile(const std::string& path, std::string* name) {
    FILE* f = _wfopen(XeniaWide(path).c_str(), L"rb");
    if (!f) return 0;
    std::vector<uint8_t> head(0x10000);
    const size_t n = fread(head.data(), 1, head.size(), f);
    uint32_t id = 0;
    std::string pkgName;
    if (n >= 4 && memcmp(head.data(), "XEX2", 4) == 0) id = TitleIdFromXex(head.data(), n);
    else if (StfsGameInfo(head.data(), n, &id, &pkgName)) { if (name) *name = pkgName; }
    else id = IsoTitleId(f);
    fclose(f);
    return id;
}
}  // namespace

uint32_t TitleIdFromFile(const std::string& path) { return ReadGameFile(path, nullptr); }

XeniaKind XeniaKindOf(const std::string& exePath) {
    std::string name = exePath.substr(FolderOf(exePath).size());
    for (size_t i = 0; i < name.size(); i++) name[i] = (char)tolower((unsigned char)name[i]);
    const bool exe = name.size() > 4 && name.compare(name.size() - 4, 4, ".exe") == 0;
    if (!exe || name.compare(0, 5, "xenia") != 0) return XENIA_UNKNOWN;
    return name.find("mousehook") != std::string::npos ? XENIA_MOUSEHOOK : XENIA_CANARY;
}

std::wstring XeniaCommandLine(const std::wstring& exe, const std::wstring& game) {
    std::wstring cmd = L"\"" + exe + L"\" --hid=xinput";
    if (!game.empty()) cmd += L" \"" + game + L"\"";
    return cmd;
}

std::wstring XeniaWide(const std::string& utf8) {
    if (utf8.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), nullptr, 0);
    std::wstring w(n > 0 ? n : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), &w[0], n);
    return w;
}

PlayWait PlayDecideWait(bool attached, uint32_t runningTitle, uint32_t wanted, int elapsedMs, int limitMs) {
    if (attached && runningTitle != 0) {
        if (wanted == 0 || runningTitle == wanted) return PLAYWAIT_READY;
        return PLAYWAIT_OTHER_GAME;
    }
    return elapsedMs >= limitMs ? PLAYWAIT_TIMEOUT : PLAYWAIT_MORE;
}

std::vector<XeniaGame> LoadXeniaGames(const std::string& exePath) {
    std::string text;
    if (!ReadText(XeniaWide(FolderOf(exePath) + "recent.toml"), text)) {
        wchar_t docs[MAX_PATH];
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, docs)))
            ReadText(std::wstring(docs) + L"\\Xenia\\recent.toml", text);
    }
    std::vector<XeniaGame> games = ParseRecentToml(text);
    for (size_t i = 0; i < games.size(); i++) games[i].titleId = TitleIdFromFile(games[i].path);
    return games;
}

std::string GameNameFromPath(const std::string& path) {
    std::string file = path.substr(FolderOf(path).size());
    std::string lower = file;
    for (size_t i = 0; i < lower.size(); i++) lower[i] = (char)tolower((unsigned char)lower[i]);
    if (lower == "default.xex") {   // an extracted game: named after its folder
        const std::string dir = FolderOf(path);
        return dir.size() > 1 ? GameNameFromPath(dir.substr(0, dir.size() - 1) + ".x") : file;
    }
    const size_t dot = file.find_last_of('.');
    return dot == std::string::npos ? file : file.substr(0, dot);
}

namespace {
std::string Utf8Of(const wchar_t* w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 1 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}
void ScanInto(const std::wstring& dir, int depth, std::vector<std::string>& out) {
    // An extracted game is its folder: its default.xex alone, nothing else inside (other .xex, DLC).
    const std::wstring def = dir + L"\\default.xex";
    const DWORD da = GetFileAttributesW(def.c_str());
    if (da != INVALID_FILE_ATTRIBUTES && !(da & FILE_ATTRIBUTE_DIRECTORY)) { out.push_back(Utf8Of(def.c_str())); return; }
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        const std::wstring full = dir + L"\\" + name;
        const size_t dot = name.find_last_of(L'.');
        const std::wstring ext = dot == std::wstring::npos ? L"" : name.substr(dot);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            // a GOD's <header>.data folder holds only its data blocks
            // 8 levels: a console Content tree (<game>\\Content\\0000000000000000\\<Title ID>\\000D0000) sits 5 deep
            if (depth < 8 && _wcsicmp(ext.c_str(), L".data") != 0) ScanInto(full, depth + 1, out);
            continue;
        }
        const bool iso = _wcsicmp(ext.c_str(), L".iso") == 0, xex = _wcsicmp(ext.c_str(), L".xex") == 0;
        const bool pkg = ext.empty() && depth >= 2;   // GOD / XBLA header: no extension, in <Title ID>\<type>
        if (!iso && !xex && !pkg) continue;
        out.push_back(Utf8Of(full.c_str()));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
}  // namespace

// shortcut: reads every file's header on each scan (fine for a few hundred games), cache by path if it gets slow.
std::vector<std::string> ListGameFiles(const std::string& dir) {
    std::vector<std::string> out;
    if (!dir.empty()) ScanInto(XeniaWide(dir), 0, out);
    return out;
}

bool ReadGameEntry(const std::string& path, XeniaGame* g) {
    const size_t slash = path.find_last_of("\\/");
    const std::string file = slash == std::string::npos ? path : path.substr(slash + 1);
    const bool pkg = file.find('.') == std::string::npos;   // GOD / XBLA header (ListGameFiles took it for one)
    std::string pkgName;
    g->path = path;
    g->titleId = ReadGameFile(path, &pkgName);
    if (pkg && !g->titleId) return false;   // not a game package (saved game, profile, DLC)
    g->name = !pkgName.empty() ? pkgName : GameNameFromPath(path);
    return true;
}

std::vector<XeniaGame> ScanGameFolder(const std::string& dir) {
    std::vector<XeniaGame> out;
    const std::vector<std::string> files = ListGameFiles(dir);
    for (size_t i = 0; i < files.size(); i++) {
        XeniaGame g;
        if (ReadGameEntry(files[i], &g)) out.push_back(g);
    }
    return out;
}

bool XeniaGameInTitle(const std::string& title, float* fps) {
    const size_t t = title.find("| [");
    if (t == std::string::npos || title.size() < t + 11) return false;
    for (size_t i = t + 3; i < t + 11; i++)
        if (!isxdigit((unsigned char)title[i])) return false;
    *fps = -1.0f;
    const size_t e = title.find(" FPS", t);
    if (e == std::string::npos) return true;
    const size_t b = title.rfind("| ", e);
    if (b == std::string::npos || b < t + 3) return true;
    char* end = nullptr;
    const double v = strtod(title.c_str() + b + 2, &end);
    if (end == title.c_str() + e && v >= 0.0) *fps = (float)v;
    return true;
}
