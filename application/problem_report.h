#pragma once
// Problem report, step 2 (2026-11-30): the text the tester agrees to send. The plugin
// writes the first problem line of a session to X360Remap_report_pending.txt
// (X360Remap/log_report.h); the Studio adds its version and the end of the plugin
// log. Header only, no console API: tested on PC (tests/test_problem_report.cpp).
#include <stdio.h>
#include <string>
#include <vector>

inline std::string PrTrimEol(const std::string& s) {
    size_t e = s.size();
    while (e > 0 && (s[e - 1] == '\r' || s[e - 1] == '\n')) e--;
    return s.substr(0, e);
}

// Step 4: the request the console sends to tools/report_receiver (plain HTTP: the
// receiver accepts it, and the console needs no certificate or correct clock).
inline std::string PrBuildHttpPost(const char* host, const char* path, const std::string& body) {
    char len[16];
    sprintf(len, "%u", (unsigned int)body.size());
    return std::string("POST ") + path + " HTTP/1.1\r\nHost: " + host +
           "\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: " + len +
           "\r\nConnection: close\r\n\r\n" + body;
}

// "HTTP/1.1 200 OK..." -> 200; anything else -> -1.
inline int PrHttpStatus(const std::string& response) {
    if (response.compare(0, 5, "HTTP/") != 0) return -1;
    const size_t sp = response.find(' ');
    if (sp == std::string::npos || sp + 4 > response.size()) return -1;
    int code = 0;
    for (size_t i = sp + 1; i < sp + 4; i++) {
        if (response[i] < '0' || response[i] > '9') return -1;
        code = code * 10 + (response[i] - '0');
    }
    return code;
}

// The pending file survives reboots (a freeze after the problem): use the log that
// still has the problem line, the current one when neither does.
inline const std::string& PrPickLog(const std::string& pendingLine, const std::string& current, const std::string& previous) {
    const std::string line = PrTrimEol(pendingLine);
    if (line.empty() || current.find(line) != std::string::npos) return current;
    return previous.find(line) != std::string::npos ? previous : current;
}

// --- Richer report (2026-12-03, HB: a report came empty, no log, nothing to go on) ---

// Lines of text containing any of keys (case sensitive), at most maxLines, the LAST ones kept.
inline std::string PrPickLines(const std::string& text, const char* const* keys, size_t nKeys, size_t maxLines) {
    std::vector<std::string> got;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        const std::string line = PrTrimEol(text.substr(pos, e - pos));
        for (size_t k = 0; k < nKeys; k++)
            if (line.find(keys[k]) != std::string::npos) { got.push_back(line); break; }
        pos = e + 1;
    }
    std::string r;
    for (size_t i = got.size() > maxLines ? got.size() - maxLines : 0; i < got.size(); i++) r += got[i] + "\n";
    return r;
}

// The last n lines.
inline std::string PrTail(const std::string& text, size_t n) {
    static const char* const kAll[] = { "" };
    return PrPickLines(text, kAll, 1, n);
}

// The plugin lines of launch.ini's [Plugins] section (which plugins DashLaunch loads).
inline std::string PrLaunchIniPlugins(const std::string& ini) {
    std::string r;
    bool in = false;
    size_t pos = 0;
    while (pos < ini.size()) {
        size_t e = ini.find('\n', pos);
        if (e == std::string::npos) e = ini.size();
        std::string line = PrTrimEol(ini.substr(pos, e - pos));
        pos = e + 1;
        size_t a = line.find_first_not_of(" \t");
        if (a == std::string::npos) continue;
        line = line.substr(a);
        if (line[0] == '[') { in = line.size() >= 9 && (line.compare(0, 9, "[Plugins]") == 0 || line.compare(0, 9, "[plugins]") == 0); continue; }
        if (in && (line[0] == 'p' || line[0] == 'P')) r += line + "\n";
    }
    return r;
}

// reporter.txt ("name Sami\r\ngithub hb-agadir\r\n", written by the Windows Studio) -> the
// "Name:" and "GitHub:" lines of the report (one line each, 48 characters at most). "" = none.
inline std::string PrReporterLines(const std::string& file) {
    std::string out;
    size_t pos = 0;
    while (pos < file.size()) {
        size_t e = file.find('\n', pos);
        if (e == std::string::npos) e = file.size();
        std::string l = PrTrimEol(file.substr(pos, e - pos));
        pos = e + 1;
        const char* keys[2][2] = { { "name ", "Name: " }, { "github ", "GitHub: " } };
        for (int k = 0; k < 2; k++) {
            const size_t n = strlen(keys[k][0]);
            if (l.compare(0, n, keys[k][0]) != 0) continue;
            std::string v = l.substr(n, 48);
            while (!v.empty() && v[v.size() - 1] == ' ') v.erase(v.size() - 1);
            if (!v.empty()) out += std::string(keys[k][1]) + v + "\n";
        }
    }
    return out;
}

inline void PrAddSection(std::string& r, const char* title, const std::string& body) {
    r += std::string("--- ") + title + " ---\n";
    r += body.empty() ? std::string("(none)\n") : body;
    if (r[r.size() - 1] != '\n') r += "\n";
}

// Health Check (2026-12-06): the plugin's version from its log's start line
// ("--- X360Remap plugin v1.4.2-pre-t1 (fork ..."), "" when not found.
inline std::string PrPluginVersion(const std::string& log) {
    static const char kTag[] = "X360Remap plugin v";
    const std::string::size_type at = log.find(kTag);
    if (at == std::string::npos) return std::string();
    const std::string::size_type b = at + sizeof(kTag) - 1;
    std::string::size_type e = b;
    while (e < log.size() && log[e] != ' ' && log[e] != '\r' && log[e] != '\n') e++;
    return log.substr(b, e - b);
}

// "What happened?" chips of the Health Check, in this order.
enum { PR_FREEZE = 1, PR_REBOOT = 2, PR_MOUSE = 4, PR_KEYBOARD = 8, PR_CONTROLLER = 16, PR_WIFI = 32, PR_OTHER = 64, PR_CHOICE_COUNT = 7 };
inline std::string PrChoices(unsigned mask) {
    static const char* const kNames[PR_CHOICE_COUNT] = { "freeze", "reboot", "mouse", "keyboard", "controller", "wifi", "other" };
    std::string r;
    for (int i = 0; i < PR_CHOICE_COUNT; i++)
        if (mask & (1u << i)) { if (!r.empty()) r += ", "; r += kNames[i]; }
    return r;
}

// The Xbox keyboard (XShowKeyboardUI) works in UTF-16, the report and the fonts in UTF-8.
inline std::string PrUtf8FromUtf16(const unsigned short* w) {
    std::string r;
    for (; w && *w; w++) {
        unsigned c = *w;
        if (c >= 0xD800 && c <= 0xDBFF && w[1] >= 0xDC00 && w[1] <= 0xDFFF) { c = 0x10000 + ((c - 0xD800) << 10) + (w[1] - 0xDC00); w++; }
        if (c < 0x80) r += (char)c;
        else if (c < 0x800) { r += (char)(0xC0 | (c >> 6)); r += (char)(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { r += (char)(0xE0 | (c >> 12)); r += (char)(0x80 | ((c >> 6) & 0x3F)); r += (char)(0x80 | (c & 0x3F)); }
        else { r += (char)(0xF0 | (c >> 18)); r += (char)(0x80 | ((c >> 12) & 0x3F)); r += (char)(0x80 | ((c >> 6) & 0x3F)); r += (char)(0x80 | (c & 0x3F)); }
    }
    return r;
}
// Up to cap - 1 UTF-16 units (BMP only: our own texts), 0-terminated. Returns the count.
inline int PrUtf16FromUtf8(const char* s, unsigned short* out, int cap) {
    int n = 0;
    const unsigned char* p = (const unsigned char*)s;
    while (p && *p && n < cap - 1) {
        unsigned c = *p++;
        if (c >= 0xE0 && p[0] && p[1]) { c = ((c & 0x0F) << 12) | ((p[0] & 0x3F) << 6) | (p[1] & 0x3F); p += 2; }
        else if (c >= 0xC0 && p[0]) { c = ((c & 0x1F) << 6) | (p[0] & 0x3F); p += 1; }
        out[n++] = (unsigned short)c;
    }
    if (cap > 0) out[n] = 0;
    return n;
}

// The USB keyboard types the description (2026-12-06, HB: "comme sur un pc"). The plugin
// publishes one HID key code and no Shift: lowercase letters, the digit row gives digits on
// both layouts. 0 = not a character. shortcut: no capitals/accents, upgrade with R4 (Shift
// and a key queue from the plugin).
inline char PrHidChar(int code, bool azerty) {
    if (code >= 0x04 && code <= 0x1D) {
        char c = (char)('a' + (code - 0x04));
        if (azerty) { if (c == 'a') c = 'q'; else if (c == 'q') c = 'a'; else if (c == 'w') c = 'z'; else if (c == 'z') c = 'w'; else if (c == 'm') c = ','; }
        return c;
    }
    if (code >= 0x1E && code <= 0x26) return (char)('1' + (code - 0x1E));
    if (code == 0x27 || code == 0x62) return '0';
    if (code >= 0x59 && code <= 0x61) return (char)('1' + (code - 0x59));   // numpad
    if (code == 0x2C) return ' ';
    if (azerty) {
        switch (code) { case 0x33: return 'm'; case 0x36: return ';'; case 0x37: return ':'; case 0x38: return '!'; case 0x2D: return ')'; case 0x2E: return '='; }
    } else {
        switch (code) { case 0x36: return ','; case 0x37: return '.'; case 0x38: return '/'; case 0x2D: return '-'; case 0x2E: return '='; case 0x34: return '\''; case 0x33: return ';'; }
    }
    return 0;
}

// R4 (2026-12-07): a press from the plugin's key queue (HID code + modifier byte) as UTF-8
// text, like a PC keyboard: Shift, AltGr (or Ctrl+Alt), AZERTY dead keys ^ and diaeresis.
// dead carries the pending dead key between presses (0 none, 1 '^', 2 diaeresis). Every
// character is Latin-1: the Studio fonts cover 0x20-0xFF only (no euro sign).
inline std::string PrLatin1(unsigned c) {
    std::string r;
    if (c < 0x80) r += (char)c;
    else { r += (char)(0xC0 | (c >> 6)); r += (char)(0x80 | (c & 0x3F)); }
    return r;
}
inline std::string PrKeyText(int code, unsigned mods, bool azerty, int& dead) {
    const bool altGr = (mods & 0x40) || ((mods & 0x11) && (mods & 0x44));
    const bool shift = (mods & 0x22) != 0;
    if ((mods & 0x11) && !altGr) return std::string();   // Ctrl+key: a shortcut, not text
    unsigned c = 0;
    if (code >= 0x04 && code <= 0x1D) {
        c = 'a' + (code - 0x04);
        if (azerty) { if (c == 'a') c = 'q'; else if (c == 'q') c = 'a'; else if (c == 'w') c = 'z'; else if (c == 'z') c = 'w'; else if (c == 'm') c = shift ? '?' : ','; }
        if (altGr) c = 0;
        else if (shift && c >= 'a' && c <= 'z') c -= 32;
    } else if (code >= 0x59 && code <= 0x62) {
        c = code == 0x62 ? '0' : '1' + (code - 0x59);   // numpad
    } else if (code == 0x54 || code == 0x55 || code == 0x56 || code == 0x57 || code == 0x63) {
        c = code == 0x54 ? '/' : code == 0x55 ? '*' : code == 0x56 ? '-' : code == 0x57 ? '+' : '.';
    } else if (code == 0x2C) {
        c = ' ';
    } else if (azerty) {
        // base, Shift, AltGr for the keys that are not letters (French AZERTY)
        static const struct { unsigned char code; unsigned short base, sh, alt; } kFr[] = {
            { 0x1E, '&', '1', 0 }, { 0x1F, 0xE9, '2', '~' }, { 0x20, '"', '3', '#' }, { 0x21, '\'', '4', '{' },
            { 0x22, '(', '5', '[' }, { 0x23, '-', '6', '|' }, { 0x24, 0xE8, '7', '`' }, { 0x25, '_', '8', '\\' },
            { 0x26, 0xE7, '9', '^' }, { 0x27, 0xE0, '0', '@' }, { 0x2D, ')', 0xB0, ']' }, { 0x2E, '=', '+', '}' },
            { 0x30, '$', 0xA3, 0 }, { 0x31, '*', 0xB5, 0 }, { 0x32, '*', 0xB5, 0 }, { 0x33, 'm', 'M', 0 },
            { 0x34, 0xF9, '%', 0 }, { 0x35, 0xB2, 0, 0 }, { 0x36, ';', '.', 0 }, { 0x37, ':', '/', 0 },
            { 0x38, '!', 0xA7, 0 }, { 0x64, '<', '>', 0 },
        };
        if (code == 0x2F && !altGr) { dead = shift ? 2 : 1; return std::string(); }
        for (size_t i = 0; i < sizeof(kFr) / sizeof(kFr[0]); i++)
            if (kFr[i].code == code) { c = altGr ? kFr[i].alt : shift ? kFr[i].sh : kFr[i].base; break; }
    } else if (!altGr) {
        static const char kUs[] = "1!2@3#4$5%6^7&8*9(0)";   // 0x1E..0x27, base then Shift
        static const struct { unsigned char code; char base, sh; } kUsP[] = {
            { 0x2D, '-', '_' }, { 0x2E, '=', '+' }, { 0x2F, '[', '{' }, { 0x30, ']', '}' }, { 0x31, '\\', '|' },
            { 0x32, '\\', '|' }, { 0x33, ';', ':' }, { 0x34, '\'', '"' }, { 0x35, '`', '~' }, { 0x36, ',', '<' },
            { 0x37, '.', '>' }, { 0x38, '/', '?' }, { 0x64, '\\', '|' },
        };
        if (code >= 0x1E && code <= 0x27) c = (unsigned char)kUs[(code - 0x1E) * 2 + (shift ? 1 : 0)];
        for (size_t i = 0; i < sizeof(kUsP) / sizeof(kUsP[0]); i++)
            if (kUsP[i].code == code) { c = (unsigned char)(shift ? kUsP[i].sh : kUsP[i].base); break; }
    }
    if (c == 0) return std::string();   // dead stays pending: a key that types nothing (Shift alone) does not cancel it
    const int d = dead;
    dead = 0;
    if (d == 0) return PrLatin1(c);
    static const char kVowels[] = "aeiouyAEIOUY";
    static const unsigned short kCirc[] = { 0xE2, 0xEA, 0xEE, 0xF4, 0xFB, 0, 0xC2, 0xCA, 0xCE, 0xD4, 0xDB, 0 };
    static const unsigned short kDiae[] = { 0xE4, 0xEB, 0xEF, 0xF6, 0xFC, 0xFF, 0xC4, 0xCB, 0xCF, 0xD6, 0xDC, 0 };
    for (int i = 0; i < 12; i++)
        if ((unsigned)kVowels[i] == c) { const unsigned a = d == 1 ? kCirc[i] : kDiae[i]; if (a) return PrLatin1(a); }
    const std::string mark = PrLatin1(d == 1 ? '^' : 0xA8);
    return c == ' ' ? mark : mark + PrLatin1(c);
}

// The receiver takes at most 64 KB (tools/report_receiver/worker.js).
inline void PrClamp(std::string& r, size_t maxBytes) {
    if (r.size() <= maxBytes) return;
    r.resize(maxBytes > 40 ? maxBytes - 40 : 0);
    r += "\n--- (report cut at the size limit) ---\n";
}

inline std::string BuildProblemReport(const std::string& pendingLine, const std::string& pluginLog,
                                      const char* appVersion, size_t maxLogLines) {
    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos < pluginLog.size()) {
        size_t e = pluginLog.find('\n', pos);
        if (e == std::string::npos) e = pluginLog.size();
        const std::string line = PrTrimEol(pluginLog.substr(pos, e - pos));
        // The plugin's sign of life, once a second: tells nothing about a problem (first console report, 2026-11-30).
        if (line.find("Heartbeat polling: alive") == std::string::npos) lines.push_back(line);
        pos = e + 1;
    }
    const std::string problem = PrTrimEol(pendingLine);
    std::string r = "X360Remap problem report\n";
    r += "Studio: " + std::string(appVersion ? appVersion : "?") + "\n";
    r += "Problem: " + (problem.empty() ? std::string("(none)") : problem) + "\n";
    if (lines.empty()) return r + "--- end of X360Remap_plugin.log ---\n(log empty)\n";
    // The start says which plugin, console and devices; the end says what happened.
    const size_t kHead = 30;
    const size_t head = lines.size() < kHead ? lines.size() : kHead;
    const size_t tail = lines.size() > head + maxLogLines ? lines.size() - maxLogLines : head;
    r += "--- start of X360Remap_plugin.log ---\n";
    for (size_t i = 0; i < head; i++) r += lines[i] + "\n";
    if (tail < lines.size()) r += "--- end of X360Remap_plugin.log ---\n";
    for (size_t i = tail; i < lines.size(); i++) r += lines[i] + "\n";
    return r;
}
