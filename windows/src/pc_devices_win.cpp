// Keyboards, mice and controllers plugged into this PC (declared in
// platform_win.h). Separate file: the tests link it without ImGui.
#include "platform_win.h"
#include "../../X360Remap/known_controllers.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <hidsdi.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

#pragma comment(lib, "hid.lib")

namespace {
std::string Narrow(const wchar_t* w) {
    if (!w || !w[0]) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    s.resize(n > 0 ? (size_t)n - 1 : 0);
    return s;
}
}  // namespace

namespace plat {

bool ParseVidPid(const std::string& path, uint16_t& vid, uint16_t& pid) {
    std::string p = path;
    for (size_t i = 0; i < p.size(); i++) p[i] = (char)toupper((unsigned char)p[i]);
    std::string::size_type v = p.find("VID_"), q = p.find("PID_");
    int vLen = 4;
    if (v == std::string::npos) {   // Bluetooth: VID&0002046D_PID&B023 (2 digits of source, then the id)
        v = p.find("VID&");
        q = p.find("PID&");
        if (v == std::string::npos || q == std::string::npos) return false;
        v += 4 + 4;   // "VID&" + "0002"
        q += 4;
    } else {
        if (q == std::string::npos) return false;
        v += 4;
        q += 4;
    }
    if (v + vLen > p.size() || q + 4 > p.size()) return false;
    char* end = nullptr;
    const std::string vs = p.substr(v, 4), ps = p.substr(q, 4);
    const unsigned long vv = strtoul(vs.c_str(), &end, 16);
    if (*end) return false;
    const unsigned long pv = strtoul(ps.c_str(), &end, 16);
    if (*end) return false;
    vid = (uint16_t)vv;
    pid = (uint16_t)pv;
    return vid != 0;
}

std::vector<PcDevice> ListPcDevices() {
    std::vector<PcDevice> out;
    UINT n = 0;
    if (GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)) != 0 || n == 0) return out;
    std::vector<RAWINPUTDEVICELIST> list(n);
    n = GetRawInputDeviceList(&list[0], &n, sizeof(RAWINPUTDEVICELIST));
    if (n == (UINT)-1) return out;
    for (UINT i = 0; i < n; i++) {
        RID_DEVICE_INFO info;
        info.cbSize = sizeof(info);
        UINT size = sizeof(info);
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICEINFO, &info, &size) == (UINT)-1) continue;
        char kind = 0;
        if (info.dwType == RIM_TYPEKEYBOARD) kind = 'K';
        else if (info.dwType == RIM_TYPEMOUSE) kind = 'M';
        else if (info.dwType == RIM_TYPEHID && info.hid.usUsagePage == 1 && (info.hid.usUsage == 4 || info.hid.usUsage == 5)) kind = 'G';
        if (!kind) continue;

        wchar_t path[512] = L"";
        size = 512;
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICENAME, path, &size) == (UINT)-1) continue;
        PcDevice d;
        d.kind = kind;
        if (!ParseVidPid(Narrow(path), d.vid, d.pid)) continue;
        bool dup = false;
        for (size_t k = 0; k < out.size() && !dup; k++) dup = out[k].vid == d.vid && out[k].pid == d.pid && out[k].kind == kind;
        if (dup) continue;
        // Name: the product string of the device (no access rights needed).
        HANDLE h = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            wchar_t name[128] = L"";
            if (HidD_GetProductString(h, name, sizeof(name))) d.name = Narrow(name);
            CloseHandle(h);
        }
        out.push_back(d);
    }
    return out;
}

std::vector<uint16_t> PcPadAxisUsages(uint16_t vid, uint16_t pid) {
    std::vector<uint16_t> out;
    UINT n = 0;
    if (GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)) != 0 || n == 0) return out;
    std::vector<RAWINPUTDEVICELIST> list(n);
    n = GetRawInputDeviceList(&list[0], &n, sizeof(RAWINPUTDEVICELIST));
    if (n == (UINT)-1) return out;
    for (UINT i = 0; i < n && out.empty(); i++) {
        RID_DEVICE_INFO info;
        info.cbSize = sizeof(info);
        UINT size = sizeof(info);
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICEINFO, &info, &size) == (UINT)-1) continue;
        if (info.dwType != RIM_TYPEHID || info.hid.usUsagePage != 1 || (info.hid.usUsage != 4 && info.hid.usUsage != 5)) continue;
        if (info.hid.dwVendorId != vid || info.hid.dwProductId != pid) continue;
        size = 0;
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_PREPARSEDDATA, nullptr, &size) != 0 || size == 0) continue;
        std::vector<BYTE> pre(size);
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_PREPARSEDDATA, &pre[0], &size) == (UINT)-1) continue;
        const PHIDP_PREPARSED_DATA pd = (PHIDP_PREPARSED_DATA)&pre[0];
        HIDP_CAPS caps;
        if (HidP_GetCaps(pd, &caps) != HIDP_STATUS_SUCCESS || caps.NumberInputValueCaps == 0) continue;
        USHORT vn = caps.NumberInputValueCaps;
        std::vector<HIDP_VALUE_CAPS> vc(vn);
        if (HidP_GetValueCaps(HidP_Input, &vc[0], &vn, pd) != HIDP_STATUS_SUCCESS) continue;
        for (USHORT k = 0; k < vn; k++) {
            if (vc[k].UsagePage != 1) continue;
            const USHORT lo = vc[k].IsRange ? vc[k].Range.UsageMin : vc[k].NotRange.Usage;
            const USHORT hi = vc[k].IsRange ? vc[k].Range.UsageMax : lo;
            for (USHORT u = lo; u <= hi && u >= lo; u++)
                if ((u >= 0x30 && u <= 0x35) || (u >= 0x36 && u <= 0x38)) out.push_back(u);   // X..Rz, Slider/Dial/Wheel
        }
    }
    return out;
}

int PadEntryAxes(uint16_t vid, uint16_t pid, const std::vector<uint16_t>& usages, HidAxisMapEntry* out) {
    if (usages.empty()) return 0;
    const HidDeviceMapping* known = AttachKnownController(vid, pid, &usages[0], (uint8_t)std::min<size_t>(usages.size(), 255), nullptr);
    int n = 0;
    if (known && known->axisMapCount > 0) {
        for (uint8_t i = 0; i < known->axisMapCount && n < 6; i++) out[n++] = known->axisMap[i];
        return n;
    }
    static int16_t ButtonsReport::* const kField[6] = { &ButtonsReport::x, &ButtonsReport::y, &ButtonsReport::z,
                                                        &ButtonsReport::rx, &ButtonsReport::ry, &ButtonsReport::rz };
    for (uint16_t u = 0x30; u <= 0x35; u++) {
        bool has = false;
        for (size_t i = 0; i < usages.size(); i++) has = has || usages[i] == u;
        if (has) { out[n].usage = u; out[n].field = kField[u - 0x30]; n++; }
    }
    return n;
}

namespace {
struct AxisReader {
    HANDLE h = INVALID_HANDLE_VALUE;
    OVERLAPPED ov = {};
    PHIDP_PREPARSED_DATA pd = nullptr;
    std::vector<HIDP_VALUE_CAPS> caps;
    std::vector<char> report;
    std::vector<PcAxisValue> values;
    uint16_t vid = 0, pid = 0;
    bool pending = false;
};
AxisReader g_ax;

std::wstring PadPath(uint16_t vid, uint16_t pid) {
    UINT n = 0;
    if (GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)) != 0 || n == 0) return std::wstring();
    std::vector<RAWINPUTDEVICELIST> list(n);
    n = GetRawInputDeviceList(&list[0], &n, sizeof(RAWINPUTDEVICELIST));
    if (n == (UINT)-1) return std::wstring();
    for (UINT i = 0; i < n; i++) {
        RID_DEVICE_INFO info;
        info.cbSize = sizeof(info);
        UINT size = sizeof(info);
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICEINFO, &info, &size) == (UINT)-1) continue;
        if (info.dwType != RIM_TYPEHID || info.hid.usUsagePage != 1 || (info.hid.usUsage != 4 && info.hid.usUsage != 5)) continue;
        if (info.hid.dwVendorId != vid || info.hid.dwProductId != pid) continue;
        wchar_t path[512] = L"";
        size = 512;
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICENAME, path, &size) == (UINT)-1) continue;
        return path;
    }
    return std::wstring();
}

void ParseReport(DWORD len) {
    for (size_t k = 0; k < g_ax.caps.size(); k++) {
        const HIDP_VALUE_CAPS& c = g_ax.caps[k];
        const USHORT u = c.IsRange ? c.Range.UsageMin : c.NotRange.Usage;
        ULONG raw = 0;
        if (HidP_GetUsageValue(HidP_Input, c.UsagePage, c.LinkCollection, u, &raw, g_ax.pd, &g_ax.report[0], len) != HIDP_STATUS_SUCCESS) continue;
        double lo = c.LogicalMin, hi = c.LogicalMax;
        if (hi <= lo) { lo = 0; hi = c.BitSize >= 32 ? 4294967295.0 : (double)((1ull << c.BitSize) - 1); }   // unsigned field
        const float v = (float)((raw - lo) / (hi - lo));
        for (size_t i = 0; i < g_ax.values.size(); i++) if (g_ax.values[i].usage == u) g_ax.values[i].v = std::max(0.0f, std::min(1.0f, v));
    }
}
}  // namespace

void PcPadAxisClose() {
    if (g_ax.h != INVALID_HANDLE_VALUE) { CancelIo(g_ax.h); CloseHandle(g_ax.h); }
    if (g_ax.ov.hEvent) CloseHandle(g_ax.ov.hEvent);
    if (g_ax.pd) HidD_FreePreparsedData(g_ax.pd);
    g_ax = AxisReader();
}

bool PcPadAxisLive(uint16_t vid, uint16_t pid, std::vector<PcAxisValue>& out) {
    if (g_ax.h != INVALID_HANDLE_VALUE && (g_ax.vid != vid || g_ax.pid != pid)) PcPadAxisClose();
    if (g_ax.h == INVALID_HANDLE_VALUE) {
        const std::wstring path = PadPath(vid, pid);
        if (path.empty()) return false;
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        g_ax.h = h; g_ax.vid = vid; g_ax.pid = pid;
        HIDP_CAPS caps;
        USHORT vn = 0;
        if (!HidD_GetPreparsedData(h, &g_ax.pd) || HidP_GetCaps(g_ax.pd, &caps) != HIDP_STATUS_SUCCESS ||
            (vn = caps.NumberInputValueCaps) == 0) { PcPadAxisClose(); return false; }
        std::vector<HIDP_VALUE_CAPS> vc(vn);
        if (HidP_GetValueCaps(HidP_Input, &vc[0], &vn, g_ax.pd) != HIDP_STATUS_SUCCESS) { PcPadAxisClose(); return false; }
        for (USHORT k = 0; k < vn; k++) {
            const USHORT u = vc[k].IsRange ? vc[k].Range.UsageMin : vc[k].NotRange.Usage;
            if (vc[k].UsagePage != 1 || u < 0x30 || u > 0x38) continue;   // X..Rz, Slider/Dial/Wheel
            g_ax.caps.push_back(vc[k]);
            PcAxisValue a = { u, 0.5f };
            g_ax.values.push_back(a);
        }
        g_ax.report.assign(caps.InputReportByteLength ? caps.InputReportByteLength : 64, 0);
        g_ax.ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }
    // every report that arrived since the last call, then the next read is queued
    for (int guard = 0; guard < 64; guard++) {
        DWORD got = 0;
        if (g_ax.pending) {
            if (!HasOverlappedIoCompleted(&g_ax.ov)) break;
            g_ax.pending = false;
            if (!GetOverlappedResult(g_ax.h, &g_ax.ov, &got, FALSE)) { PcPadAxisClose(); return false; }   // unplugged
            if (got) ParseReport(got);
        }
        ResetEvent(g_ax.ov.hEvent);
        if (ReadFile(g_ax.h, &g_ax.report[0], (DWORD)g_ax.report.size(), &got, &g_ax.ov)) { if (got) ParseReport(got); continue; }
        if (GetLastError() != ERROR_IO_PENDING) { PcPadAxisClose(); return false; }
        g_ax.pending = true;
    }
    out = g_ax.values;
    return true;
}

uint16_t PickMovedAxis(const std::vector<PcAxisValue>& base, const std::vector<PcAxisValue>& now,
                       const std::vector<uint16_t>& taken) {
    uint16_t best = 0;
    float most = 0.35f;
    for (size_t i = 0; i < now.size(); i++) {
        if (std::find(taken.begin(), taken.end(), now[i].usage) != taken.end()) continue;
        for (size_t j = 0; j < base.size(); j++) {
            if (base[j].usage != now[i].usage) continue;
            const float d = std::fabs(now[i].v - base[j].v);
            if (d > most) { most = d; best = now[i].usage; }
        }
    }
    return best;
}

std::string SdlMappingLine(uint16_t vid, uint16_t pid, const std::string& name, const int* btnIdx,
                           const HidAxisMapEntry* axes, int axisCount, const std::vector<uint16_t>& present) {
    char buf[64];
    _snprintf(buf, sizeof(buf) - 1, "03000000%02x%02x0000%02x%02x000000000000", vid & 0xFF, vid >> 8, pid & 0xFF, pid >> 8);
    buf[sizeof(buf) - 1] = 0;
    std::string clean;   // a comma would break the line
    for (size_t i = 0; i < name.size(); i++) clean += name[i] == ',' ? ' ' : name[i];
    std::string out = std::string(buf) + "," + (clean.empty() ? "USB controller" : clean) + ",";
    // cells in kPadFieldNames order: A B X Y LB RB LT RT L3 R3 START BACK GUIDE DU DD DL DR
    static const char* const kRole[17] = { "a", "b", "x", "y", "leftshoulder", "rightshoulder", "lefttrigger", "righttrigger",
                                           "leftstick", "rightstick", "start", "back", "guide", "dpup", "dpdown", "dpleft", "dpright" };
    static const char* const kHat[4] = { "h0.1", "h0.4", "h0.8", "h0.2" };   // up down left right
    // SDL axis number: the present axes in DirectInput order (X Y Z Rx Ry Rz), then up to two sliders.
    std::vector<uint16_t> order;
    for (uint16_t u = 0x30; u <= 0x35; u++)
        if (std::find(present.begin(), present.end(), u) != present.end()) order.push_back(u);
    for (size_t i = 0; i < present.size() && order.size() < 8; i++)
        if (present[i] >= 0x36 && present[i] <= 0x38 && std::find(order.begin(), order.end(), present[i]) == order.end()) order.push_back(present[i]);
    bool trigAxis[2] = { false, false };
    for (int i = 0; i < axisCount; i++) {
        const size_t at = std::find(order.begin(), order.end(), axes[i].usage) - order.begin();
        if (at >= order.size()) continue;
        const char* role = axes[i].field == &ButtonsReport::x ? "leftx" : axes[i].field == &ButtonsReport::y ? "lefty"
                         : axes[i].field == &ButtonsReport::z ? "rightx" : axes[i].field == &ButtonsReport::rz ? "righty"
                         : axes[i].field == &ButtonsReport::rx ? "lefttrigger" : axes[i].field == &ButtonsReport::ry ? "righttrigger" : nullptr;
        if (!role) continue;
        if (axes[i].field == &ButtonsReport::rx) trigAxis[0] = true;
        if (axes[i].field == &ButtonsReport::ry) trigAxis[1] = true;
        _snprintf(buf, sizeof(buf) - 1, "%s:a%d,", role, (int)at);
        buf[sizeof(buf) - 1] = 0;
        out += buf;
    }
    for (int c = 0; c < 17; c++) {
        if ((c == 6 && trigAxis[0]) || (c == 7 && trigAxis[1])) continue;   // trigger already an axis
        if (btnIdx[c] >= 0) _snprintf(buf, sizeof(buf) - 1, "%s:b%d,", kRole[c], btnIdx[c]);
        else if (c >= 13) _snprintf(buf, sizeof(buf) - 1, "%s:%s,", kRole[c], kHat[c - 13]);
        else continue;
        buf[sizeof(buf) - 1] = 0;
        out += buf;
    }
    return out + "platform:Windows,";
}

}  // namespace plat
