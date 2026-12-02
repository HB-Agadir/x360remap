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
