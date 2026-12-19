// Problem report step 4 (2026-11-30): POST the report to tools/report_receiver over
// plain HTTP. Same network setup as XexUtils/src/Socket.cpp (used by homebrew on RGH):
// the console's own NetDll_* functions, XNet security bypassed, socket option 0x5801 =
// no XNet encryption. Never Xbox Live. Separate file: XexUtils headers stay out of main.cpp.
#include "../XexUtils/src/pch.h"
#include "../XexUtils/src/SystemSocket.h"
#include "problem_report.h"
#include "report_send.h"

static const char* kReportHost = "x360remap-reports.x360remap.workers.dev";

static IN_ADDR Resolve(std::string& why) {
    IN_ADDR ip;
    ip.s_addr = INADDR_NONE;
    XNDNS* dns = nullptr;
    HANDLE ev = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    if (XNetDnsLookup(kReportHost, ev, &dns) == 0 && dns) {
        if (dns->iStatus == WSAEINPROGRESS) WaitForSingleObject(ev, 5000);
        if (dns->iStatus == 0 && dns->cina > 0) ip = dns->aina[0];
        XNetDnsRelease(dns);
    }
    CloseHandle(ev);
    if (ip.s_addr == INADDR_NONE) why = "no network (DNS)";
    return ip;
}

static bool Post(IN_ADDR ip, const std::string& report, std::string& why) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { why = "socket"; return false; }
    BOOL yes = TRUE;
    DWORD ms = 8000;
    setsockopt(s, SOL_SOCKET, 0x5801, reinterpret_cast<const char*>(&yes), sizeof(yes));
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(80);
    a.sin_addr = ip;
    bool ok = false;
    if (connect(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0) {
        why = "connect";
    } else {
        const std::string req = PrBuildHttpPost(kReportHost, "/report", report);
        size_t sent = 0;
        while (sent < req.size()) {
            const int n = send(s, req.data() + sent, (int)(req.size() - sent), 0);
            if (n <= 0) break;
            sent += (size_t)n;
        }
        std::string resp;
        char buf[512];
        int n;
        while (sent == req.size() && resp.size() < 4096 && (n = recv(s, buf, sizeof(buf), 0)) > 0)
            resp.append(buf, (size_t)n);
        const int status = PrHttpStatus(resp);
        ok = status == 200;
        if (!ok) {
            char t[32];
            _snprintf(t, sizeof(t) - 1, sent == req.size() ? "HTTP %d" : "send", status);
            t[sizeof(t) - 1] = 0;
            why = t;
        }
    }
    shutdown(s, SD_BOTH);
    closesocket(s);
    return ok;
}

bool NetLinkUp() {
    XNetStartupParams xnsp = {};
    xnsp.cfgSizeOfStruct = sizeof(xnsp);
    xnsp.cfgFlags = XNET_STARTUP_BYPASS_SECURITY;
    if (XNetStartup(&xnsp) != 0) return false;
    const bool up = (XNetGetEthernetLinkStatus() & XNET_ETHERNET_LINK_ACTIVE) != 0;
    XNetCleanup();
    return up;
}

// shortcut: blocks the Studio up to ~20 s (DNS 5 s + 8 s timeouts); move to a thread if testers complain.
bool SendProblemReport(const std::string& report, std::string& why) {
    XNetStartupParams xnsp = {};
    xnsp.cfgSizeOfStruct = sizeof(xnsp);
    xnsp.cfgFlags = XNET_STARTUP_BYPASS_SECURITY;
    if (XNetStartup(&xnsp) != 0) { why = "XNetStartup"; return false; }
    WSADATA wsa = {};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { why = "WSAStartup"; XNetCleanup(); return false; }
    const IN_ADDR ip = Resolve(why);
    const bool ok = ip.s_addr != INADDR_NONE && Post(ip, report, why);
    WSACleanup();
    XNetCleanup();
    return ok;
}
