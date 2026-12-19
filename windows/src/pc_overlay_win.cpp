// PC in-game display: see pc_overlay_win.h.
// One thread: every half second it samples the PC (Xenia's title, CPU, GPU, memory); every
// 33 ms, while a Xenia window with a game is in front, it draws the overlay into two layered,
// click-through, topmost windows (input drawing, stats) placed over Xenia's picture.
#include "pc_overlay_win.h"
#include "pad_profile_win.h"

#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <xinput.h>
#include <stdio.h>
#include <string.h>
#include <thread>
#include <vector>

#include "../../application/overlay_preview.h"
#include "pad_input_win.h"
#include "pc_keys_art.h"
#include "platform_win.h"
#include "win_i18n.h"
#include "xenia_games_win.h"

#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "xinput9_1_0.lib")

namespace {

std::mutex& StatsLock() { static std::mutex* m = new std::mutex(); return *m; }   // never destroyed: the thread outlives main
PcStats g_stats;

// --- Xenia's window ---------------------------------------------------------------------
// A visible top-level window of a "xenia*" process (not Xenia Camera Finder) whose title shows a game's FPS.
struct FindCtx { HWND hwnd; float fps; };

bool IsXeniaProcess(DWORD pid) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    wchar_t path[MAX_PATH] = { 0 };
    DWORD n = MAX_PATH;
    const bool ok = QueryFullProcessImageNameW(h, 0, path, &n) != 0;
    CloseHandle(h);
    if (!ok) return false;
    const wchar_t* name = wcsrchr(path, L'\\');
    name = name ? name + 1 : path;
    return _wcsnicmp(name, L"xenia", 5) == 0 && _wcsnicmp(name, L"xeniacamerafinder", 17) != 0;
}

bool XeniaTitleFps(HWND w, float* fps) {
    wchar_t t[512] = { 0 };
    GetWindowTextW(w, t, 511);
    char a[1024] = { 0 };
    WideCharToMultiByte(CP_UTF8, 0, t, -1, a, sizeof(a) - 1, nullptr, nullptr);
    return XeniaGameInTitle(a, fps);
}

BOOL CALLBACK FindXenia(HWND w, LPARAM lp) {
    FindCtx* c = (FindCtx*)lp;
    if (!IsWindowVisible(w)) return TRUE;
    float fps = 0.0f;
    if (!XeniaTitleFps(w, &fps)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (!IsXeniaProcess(pid)) return TRUE;
    c->hwnd = w; c->fps = fps;
    return FALSE;
}

// --- Windows counters -------------------------------------------------------------------
uint64_t FileTimeU(const FILETIME& f) { return ((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime; }

struct Sampler {
    uint64_t idle = 0, total = 0;
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER gpu = nullptr;

    void Sample(PcStats& s) {
        FindCtx c = { nullptr, 0.0f };
        EnumWindows(FindXenia, (LPARAM)&c);
        s.xenia = c.hwnd != nullptr;
        s.fps = c.fps;

        FILETIME fi, fk, fu;
        if (GetSystemTimes(&fi, &fk, &fu)) {   // kernel time includes idle
            const uint64_t i = FileTimeU(fi), t = FileTimeU(fk) + FileTimeU(fu);
            if (total && t > total) s.cpu = 100.0f * (1.0f - (float)(i - idle) / (float)(t - total));
            idle = i; total = t;
        }

        MEMORYSTATUSEX m;
        m.dwLength = sizeof(m);
        if (GlobalMemoryStatusEx(&m)) {
            s.ramTotalGb = m.ullTotalPhys / 1073741824.0f;
            s.ramUsedGb = (m.ullTotalPhys - m.ullAvailPhys) / 1073741824.0f;
        }

        // GPU: the 3D engines of every process, as Task Manager adds them up.
        if (!query && PdhOpenQueryW(nullptr, 0, &query) == ERROR_SUCCESS &&
            PdhAddEnglishCounterW(query, L"\\GPU Engine(*engtype_3D)\\Utilization Percentage", 0, &gpu) != ERROR_SUCCESS) {
            PdhCloseQuery(query);
            query = nullptr; gpu = nullptr;
        }
        if (query && PdhCollectQueryData(query) == ERROR_SUCCESS) {
            DWORD bytes = 0, count = 0;
            if (PdhGetFormattedCounterArrayW(gpu, PDH_FMT_DOUBLE, &bytes, &count, nullptr) == PDH_MORE_DATA && bytes) {
                std::vector<unsigned char> buf(bytes);
                PDH_FMT_COUNTERVALUE_ITEM_W* items = (PDH_FMT_COUNTERVALUE_ITEM_W*)&buf[0];
                if (PdhGetFormattedCounterArrayW(gpu, PDH_FMT_DOUBLE, &bytes, &count, items) == ERROR_SUCCESS) {
                    double sum = 0.0;
                    for (DWORD k = 0; k < count; k++)
                        if (items[k].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA || items[k].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA) sum += items[k].FmtValue.doubleValue;
                    s.gpu = (float)(sum > 100.0 ? 100.0 : sum);
                }
            }
        }
    }
};

// --- Layered windows --------------------------------------------------------------------
// A 32-bit premultiplied BGRA picture shown at a screen position, the mouse goes through it.
struct Layer {
    HWND hwnd = nullptr;
    bool shown = false;

    void Show(const std::vector<uint32_t>& px, int w, int h, int x, int y) {
        if (w <= 0 || h <= 0) { Hide(); return; }
        if (!hwnd) {
            hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                                   L"X360RemapPcOverlay", L"", WS_POPUP, x, y, w, h, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!hwnd) return;
        }
        HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bmp && bits) {
            memcpy(bits, &px[0], (size_t)w * h * 4);
            HGDIOBJ old = SelectObject(dc, bmp);
            POINT dst = { x, y }, src = { 0, 0 };
            SIZE size = { w, h };
            BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            UpdateLayeredWindow(hwnd, screen, &dst, &size, dc, &src, 0, &bf, ULW_ALPHA);
            SelectObject(dc, old);
        }
        if (bmp) DeleteObject(bmp);
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        if (!shown) { ShowWindow(hwnd, SW_SHOWNOACTIVATE); shown = true; }
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    void Hide() { if (hwnd && shown) { ShowWindow(hwnd, SW_HIDE); shown = false; } }
};

// --- Input drawing ------------------------------------------------------------------------
uint32_t PackRgba(unsigned r, unsigned g, unsigned b, unsigned a) { return r | (g << 8) | (b << 16) | (a << 24); }

const struct { uint8_t hid; int vk; } kKeys[] = {   // the keys the drawing shows (overlay_page_win's list)
    { 0x1A, 'W' }, { 0x04, 'A' }, { 0x16, 'S' }, { 0x07, 'D' }, { 0x2C, VK_SPACE }, { 0x06, 'C' },
    { 0x15, 'R' }, { 0x08, 'E' }, { 0x14, 'Q' }, { 0x09, 'F' }, { 0x17, 'T' }, { 0x0A, 'G' },
};
bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

void ReadInput(OverlayLiveInput& in) {
    in = OverlayLiveInput();
    in.valid = true;
    bool pad = false;
    for (DWORD i = 0; i < 4 && !pad; i++) {
        XINPUT_STATE st;
        if (XInputGetState(i, &st) != ERROR_SUCCESS) continue;
        pad = true;
        in.padButtons = st.Gamepad.wButtons;
        in.lt = st.Gamepad.bLeftTrigger; in.rt = st.Gamepad.bRightTrigger;
        in.lx = st.Gamepad.sThumbLX; in.ly = st.Gamepad.sThumbLY; in.rx = st.Gamepad.sThumbRX; in.ry = st.Gamepad.sThumbRY;
    }
    if (!pad) { PcPadRaw raw; if (ReadPcPad(raw) && raw.entry) PcPadToXbox(raw, in); }
    int n = 0;
    for (size_t i = 0; i < sizeof(kKeys) / sizeof(kKeys[0]) && n < 6; i++)
        if (Down(kKeys[i].vk)) in.keys[n++] = kKeys[i].hid;
    if (Down(VK_LCONTROL)) in.mods |= 0x01;
    if (Down(VK_LSHIFT))   in.mods |= 0x02;
    if (Down(VK_LMENU))    in.mods |= 0x04;
    if (Down(VK_LBUTTON)) in.mouse |= 0x01;
    if (Down(VK_RBUTTON)) in.mouse |= 0x02;
    if (Down(VK_MBUTTON)) in.mouse |= 0x04;
}

// The block of the 1280x720 canvas, scaled by k (bilinear), as premultiplied BGRA.
void ScaleBlock(const std::vector<uint32_t>& canvas, int bx, int by, int bw, int bh, float k, std::vector<uint32_t>& out, int& ow, int& oh) {
    ow = (int)(bw * k + 0.5f); oh = (int)(bh * k + 0.5f);
    out.assign((size_t)ow * oh, 0);
    for (int y = 0; y < oh; y++) {
        const float sy = by + (y + 0.5f) / k - 0.5f;
        const int y0 = sy < 0 ? 0 : (int)sy, y1 = y0 + 1 < OVPV_H ? y0 + 1 : y0;
        const float fy = sy - y0 < 0 ? 0 : sy - y0;
        for (int x = 0; x < ow; x++) {
            const float sx = bx + (x + 0.5f) / k - 0.5f;
            const int x0 = sx < 0 ? 0 : (int)sx, x1 = x0 + 1 < OVPV_W ? x0 + 1 : x0;
            const float fx = sx - x0 < 0 ? 0 : sx - x0;
            const uint32_t q[4] = { canvas[(size_t)y0 * OVPV_W + x0], canvas[(size_t)y0 * OVPV_W + x1], canvas[(size_t)y1 * OVPV_W + x0], canvas[(size_t)y1 * OVPV_W + x1] };
            const float wq[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
            float c[4] = { 0, 0, 0, 0 };   // premultiplied r, g, b, a
            for (int i = 0; i < 4; i++) {
                const float a = (q[i] >> 24) / 255.0f;
                c[0] += wq[i] * (q[i] & 255) * a; c[1] += wq[i] * ((q[i] >> 8) & 255) * a; c[2] += wq[i] * ((q[i] >> 16) & 255) * a; c[3] += wq[i] * a * 255.0f;
            }
            out[(size_t)y * ow + x] = (uint32_t)(c[2] + 0.5f) | ((uint32_t)(c[1] + 0.5f) << 8) | ((uint32_t)(c[0] + 0.5f) << 16) | ((uint32_t)(c[3] + 0.5f) << 24);
        }
    }
}

// --- PC keyboard drawing ------------------------------------------------------------------
}  // namespace (closed for PcKeysRender, public in pc_overlay_win.h)
namespace {
std::mutex g_keysLock;
std::vector<uint8_t> g_keyHids = { 0x14, 0x1A, 0x08, 0x15, 0x17, 0x04, 0x16, 0x07, 0x09, 0x0A, 0xE1, 0x2C, 0xE0 };   // until the UI sets them

int VkOfHid(uint8_t hid) {
    uint16_t scan = 0; bool ext = false;
    if (!ScanFromHidUsage(hid, &scan, &ext)) return 0;
    return (int)MapVirtualKeyW(scan | (ext ? 0xE000u : 0u), MAPVK_VSC_TO_VK_EX);
}

// The name on the key: AZERTY players see their letters on the same positions.
std::wstring KeyLabel(uint8_t h, bool fr) {
    if (fr) {
        switch (h) { case 0x14: return L"A"; case 0x04: return L"Q"; case 0x1A: return L"Z"; case 0x1D: return L"W";
                     case 0x33: return L"M"; case 0x10: return L","; }
    }
    if (h >= 0x04 && h <= 0x1D) return std::wstring(1, (wchar_t)(L'A' + h - 0x04));
    if (h >= 0x1E && h <= 0x26) return std::wstring(1, (wchar_t)(L'1' + h - 0x1E));
    if (h == 0x27) return L"0";
    if (h >= 0x3A && h <= 0x45) { wchar_t b[8]; swprintf(b, 8, L"F%u", (unsigned)(h - 0x39)); return b; }
    switch (h) {
        case 0x28: return fr ? L"Entr\u00E9e" : L"Enter";
        case 0x29: return fr ? L"\u00C9chap" : L"Esc";
        case 0x2A: return L"\u232B";
        case 0x2B: return L"Tab";
        case 0x2C: return fr ? L"Espace" : L"Space";
        case 0x39: return fr ? L"Verr" : L"Caps";
        case 0x4F: return L"\u2192"; case 0x50: return L"\u2190"; case 0x51: return L"\u2193"; case 0x52: return L"\u2191";
        case 0xE0: case 0xE4: return L"Ctrl";
        case 0xE1: case 0xE5: return fr ? L"Maj" : L"Shift";
        case 0xE2: case 0xE6: return L"Alt";
    }
    wchar_t b[8]; swprintf(b, 8, L"%02X", (unsigned)h); return b;
}

// Which assigned key goes on which of the drawing's 13 keys: movement keys on their usual
// places, Space / Shift / Ctrl on the wide ones, the rest left to right.
// shortcut: 13 keys at most are drawn; a profile with more shows the first ones only.
void LayoutKeys(uint8_t slot[13]) {
    std::vector<uint8_t> hids;
    { std::lock_guard<std::mutex> l(g_keysLock); hids = g_keyHids; }
    memset(slot, 0, 13);
    static const struct { uint8_t hid; int at; } kHome[] = {
        { 0x1A, 1 }, { 0x04, 5 }, { 0x16, 6 }, { 0x07, 7 }, { 0x2C, 11 }, { 0xE1, 10 }, { 0xE0, 12 } };
    std::vector<uint8_t> rest;
    for (size_t i = 0; i < hids.size(); i++) {
        bool placed = false, dup = false;
        for (int k = 0; k < 13; k++) dup = dup || slot[k] == hids[i];
        for (size_t j = 0; j < rest.size(); j++) dup = dup || rest[j] == hids[i];
        if (dup) continue;
        for (size_t j = 0; j < sizeof(kHome) / sizeof(kHome[0]) && !placed; j++)
            if (kHome[j].hid == hids[i]) { slot[kHome[j].at] = hids[i]; placed = true; }
        if (!placed) rest.push_back(hids[i]);
    }
    static const int kOrder[13] = { 2, 3, 0, 4, 8, 9, 1, 5, 6, 7, 11, 10, 12 };
    size_t r = 0;
    for (int i = 0; i < 13 && r < rest.size(); i++)
        if (!slot[kOrder[i]]) slot[kOrder[i]] = rest[r++];
}
}  // namespace

void PcOverlaySetKeys(const std::vector<uint8_t>& hids) {
    std::lock_guard<std::mutex> l(g_keysLock);
    g_keyHids = hids;
}

// HB's keyboard and mouse drawing (_design_refs/keyboard_mouse.svg, pc_keys_art.h): 13 keys and
// the mouse, filled with the "pressed" colour when held, labelled with the key each one stands for.
void PcKeysRender(const OverlaySettings& s, const OverlayLiveInput* in, uint8_t* base, int pitch,
                  uint32_t (*pack)(unsigned r, unsigned g, unsigned b, unsigned a),
                  int* blockX, int* blockY, int* blockW, int* blockH) {
    for (int y = 0; y < OVPV_H; y++) {
        uint32_t* row = (uint32_t*)(base + (size_t)y * pitch);
        for (int x = 0; x < OVPV_W; x++) row[x] = pack(0, 0, 0, 0);
    }
    const int W = PC_KEYS_W, H = PC_KEYS_H;
    int bx = (int)s.keysX, by = (int)s.keysY;
    if (bx + W > OVPV_W - 10) bx = OVPV_W - 10 - W;
    if (by + H > OVPV_H - 10) by = OVPV_H - 10 - H;
    if (bx < 0) bx = 0;
    if (by < 0) by = 0;
    *blockX = bx; *blockY = by; *blockW = W; *blockH = H;

    const bool fr = GetLanguage() == LANG_FR;
    uint8_t hid[13];
    LayoutKeys(hid);
    std::wstring label[13];
    bool on[PC_KEYS_COUNT] = {};
    for (int i = 0; i < 13; i++) {
        if (!hid[i]) continue;
        label[i] = KeyLabel(hid[i], fr);
        const int vk = in ? VkOfHid(hid[i]) : 0;
        on[i] = vk && Down(vk);
    }
    if (in) {
        on[13] = (in->mouse & 0x01) != 0; on[14] = (in->mouse & 0x02) != 0; on[15] = (in->mouse & 0x04) != 0;
    }
    const unsigned cOn = s.colorOn, cOff = s.colorOff;
    auto put = [&](int x, int y, unsigned c, unsigned a) {
        if (x < 0 || y < 0 || x >= W || y >= H) return;
        ((uint32_t*)(base + (size_t)(by + y) * pitch))[bx + x] = pack((c >> 16) & 255, (c >> 8) & 255, c & 255, a);
    };
    for (int k = 0; k < PC_KEYS_COUNT; k++)
        for (int i = 0; i < kPcKeysLen[k]; i++)
            put(kPcKeys[k][2 * i], kPcKeys[k][2 * i + 1], on[k] ? cOn : 0x161A22, on[k] ? 245 : 185);
    for (size_t i = 0; i < sizeof(kPcKeysOutline) / sizeof(kPcKeysOutline[0]) / 2; i++)
        put(kPcKeysOutline[2 * i], kPcKeysOutline[2 * i + 1], cOff, 235);

    // The labels: GDI text on black, its strongest channel is its coverage.
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) { if (bmp) DeleteObject(bmp); DeleteDC(dc); return; }
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    HFONT font = CreateFontW(-14, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    for (int k = 0; k < 13; k++) {
        memset(bits, 0, (size_t)W * H * 4);
        const int cx = kPcKeysCenter[2 * k], cy = kPcKeysCenter[2 * k + 1];
        RECT r = { cx - 40, cy - 12, cx + 40, cy + 12 };
        if (label[k].empty()) continue;   // a key the profile does not use: drawn, no name
        DrawTextW(dc, label[k].c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        GdiFlush();
        const uint32_t* src = (const uint32_t*)bits;
        for (int y = r.top < 0 ? 0 : r.top; y < r.bottom && y < H; y++)
            for (int x = r.left < 0 ? 0 : r.left; x < r.right && x < W; x++) {
                const unsigned cov = src[(size_t)y * W + x] & 255;
                if (cov < 40) continue;
                // over the key's fill: dark text on a pressed key, the resting colour otherwise
                const unsigned f = on[k] ? cOn : 0x161A22, t = on[k] ? 0x101010 : cOff;
                unsigned c = 0;
                for (int sh = 0; sh < 24; sh += 8)
                    c |= ((((f >> sh) & 255) * (255 - cov) + ((t >> sh) & 255) * cov) / 255) << sh;
                put(x, y, c, on[k] ? 245 : (185 + (70 * cov) / 255));
            }
    }
    SelectObject(dc, oldFont); DeleteObject(font);
    SelectObject(dc, oldBmp); DeleteObject(bmp);
    DeleteDC(dc);
}

namespace {

// --- Stats box ----------------------------------------------------------------------------
// GDI draws the coloured text on black; on black, a pixel is its premultiplied colour and its
// strongest channel its coverage. Under it a dark rounded box.
void DrawStats(const OverlaySettings& s, const PcStats& st, float k, std::vector<uint32_t>& out, int& w, int& h) {
    w = h = 0;
    std::vector<std::pair<std::string, std::string> > items;
    for (int i = 0; i < PC_ST_COUNT; i++) {
        std::string l, v;
        if (PcStatText(s, st, i, l, v)) items.push_back(std::make_pair(l, v));
    }
    if (items.empty()) return;
    const int fh = (int)(18.0f * k + 0.5f), pad = (int)(10.0f * k), gap = (int)(16.0f * k), lineH = (int)(fh * 1.35f);
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = CreateFontW(-fh, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, font);
    std::vector<int> lw(items.size()), vw(items.size());
    int rowW = 0, colW = 0;
    for (size_t i = 0; i < items.size(); i++) {
        SIZE a, b;
        GetTextExtentPoint32A(dc, (items[i].first + " ").c_str(), (int)items[i].first.size() + 1, &a);
        GetTextExtentPoint32A(dc, items[i].second.c_str(), (int)items[i].second.size(), &b);
        lw[i] = a.cx; vw[i] = b.cx;
        rowW += a.cx + b.cx + (i ? gap : 0);
        if (a.cx + b.cx > colW) colW = a.cx + b.cx;
    }
    w = (s.statsVertical ? colW : rowW) + 2 * pad;
    h = (s.statsVertical ? (int)items.size() * lineH : lineH) + 2 * pad - (lineH - fh) ;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) { SelectObject(dc, oldFont); DeleteObject(font); if (bmp) DeleteObject(bmp); DeleteDC(dc); w = h = 0; return; }
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    memset(bits, 0, (size_t)w * h * 4);
    SetBkMode(dc, TRANSPARENT);
    const unsigned on = s.colorOn, off = s.colorOff;
    int x = pad, y = pad;
    for (size_t i = 0; i < items.size(); i++) {
        SetTextColor(dc, RGB((off >> 16) & 255, (off >> 8) & 255, off & 255));
        TextOutA(dc, x, y, items[i].first.c_str(), (int)items[i].first.size());
        SetTextColor(dc, RGB((on >> 16) & 255, (on >> 8) & 255, on & 255));
        TextOutA(dc, x + lw[i], y, items[i].second.c_str(), (int)items[i].second.size());
        if (s.statsVertical) y += lineH; else x += lw[i] + vw[i] + gap;
    }
    GdiFlush();
    out.assign((size_t)w * h, 0);
    const uint32_t* src = (const uint32_t*)bits;
    const float r = 8.0f * k, boxA = 170.0f / 255.0f;
    for (int py = 0; py < h; py++)
        for (int px = 0; px < w; px++) {
            // rounded corners: outside the quarter circles nothing is drawn
            const float dx = px < r ? r - px : (px > w - 1 - r ? px - (w - 1 - r) : 0.0f), dy = py < r ? r - py : (py > h - 1 - r ? py - (h - 1 - r) : 0.0f);
            if (dx * dx + dy * dy > r * r) continue;
            const uint32_t t = src[(size_t)py * w + px];
            const unsigned tb = t & 255, tg = (t >> 8) & 255, tr = (t >> 16) & 255;
            const unsigned cov = tr > tg ? (tr > tb ? tr : tb) : (tg > tb ? tg : tb);
            const float rest = (1.0f - cov / 255.0f) * boxA;   // the box under what the text leaves
            const unsigned a = (unsigned)(cov + rest * 255.0f + 0.5f);
            const unsigned b = tb + (unsigned)(rest * 0x0F), g = tg + (unsigned)(rest * 0x09), rr = tr + (unsigned)(rest * 0x05);
            out[(size_t)py * w + px] = (b > 255 ? 255 : b) | ((g > 255 ? 255 : g) << 8) | ((rr > 255 ? 255 : rr) << 16) | ((a > 255 ? 255 : a) << 24);
        }
    SelectObject(dc, oldBmp);
    SelectObject(dc, oldFont);
    DeleteObject(bmp);
    DeleteObject(font);
    DeleteDC(dc);
}

// --- The thread ---------------------------------------------------------------------------
void Run() {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"X360RemapPcOverlay";
    RegisterClassW(&wc);

    Sampler sampler;
    Layer input, stats;
    OverlaySettings s;
    PcOverlayLoad(s);
    uint64_t stamp = plat::FileStamp(PcOverlaySettingsPath());
    bool visible = true, f8Was = false;
    // Redraw a layer only when what it shows changed: the overlay idles at almost no CPU.
    OverlayLiveInput lastLive;
    int gen = 0, inputGen = -1, statsGen = -1, lastOx = 0, lastOy = 0;
    float lastK = 0.0f, lastFps = -2.0f;
    ULONGLONG nextSample = 0;
    std::vector<uint32_t> canvas((size_t)OVPV_W * OVPV_H), px;
    for (;;) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        const ULONGLONG now = GetTickCount64();
        if (now >= nextSample) {
            nextSample = now + 500;
            PcStats st;
            { std::lock_guard<std::mutex> l(StatsLock()); st = g_stats; }
            sampler.Sample(st);
            { std::lock_guard<std::mutex> l(StatsLock()); g_stats = st; }
            statsGen = -1;
            const uint64_t t = plat::FileStamp(PcOverlaySettingsPath());
            if (t != stamp) { stamp = t; PcOverlayLoad(s); gen++; }   // the page saved: applied at once
        }
        // Only over a Xenia window in front, with a game (its title shows FPS).
        HWND fg = GetForegroundWindow();
        float fps = 0.0f;
        DWORD pid = 0;
        if (fg) GetWindowThreadProcessId(fg, &pid);
        const bool over = fg && !IsIconic(fg) && XeniaTitleFps(fg, &fps) && IsXeniaProcess(pid);
        const bool f8 = Down(VK_F8);
        if (over && f8 && !f8Was) visible = !visible;
        f8Was = f8;
        if (!over || !visible) { input.Hide(); stats.Hide(); inputGen = statsGen = -1; Sleep(over ? 33 : 200); continue; }

        // Xenia's picture: 16:9 in its client area, letterboxed
        RECT cr;
        GetClientRect(fg, &cr);
        POINT org = { 0, 0 };
        ClientToScreen(fg, &org);
        const int cw = cr.right, ch = cr.bottom;
        const float k = (float)cw / OVPV_W < (float)ch / OVPV_H ? (float)cw / OVPV_W : (float)ch / OVPV_H;
        const int ox = org.x + (int)((cw - OVPV_W * k) * 0.5f), oy = org.y + (int)((ch - OVPV_H * k) * 0.5f);
        if (k != lastK || ox != lastOx || oy != lastOy) { lastK = k; lastOx = ox; lastOy = oy; inputGen = statsGen = -1; }
        if (fps != lastFps) { lastFps = fps; statsGen = -1; }

        OverlayLiveInput live;
        if (s.showKeys || s.showPad) ReadInput(live);
        if ((s.showKeys || s.showPad) && inputGen == gen && memcmp(&live, &lastLive, sizeof(live)) == 0) {
            // unchanged
        } else if (s.showKeys || s.showPad) {
            OverlaySettings only = s;
            only.showStats = only.showInfo = false;
            lastLive = live;
            inputGen = gen;
            int bx = 0, by = 0, bw = 0, bh = 0;
            {
                std::lock_guard<std::mutex> l(PcOverlayRenderLock());
                OverlayPreviewSetFrench(GetLanguage() == LANG_FR);
                if (only.showKeys) PcKeysRender(only, &live, (uint8_t*)&canvas[0], OVPV_W * 4, PackRgba, &bx, &by, &bw, &bh);
                else OverlayPreviewRenderLive(only, &live, (uint8_t*)&canvas[0], OVPV_W * 4, PackRgba, &bx, &by, &bw, &bh);
            }
            int w = 0, h = 0;
            if (bw > 0) ScaleBlock(canvas, bx, by, bw, bh, k, px, w, h);
            if (w > 0) input.Show(px, w, h, ox + (int)(bx * k), oy + (int)(by * k)); else input.Hide();
        } else {
            input.Hide();
        }
        if (s.showStats && statsGen == gen) {
            // unchanged
        } else if (s.showStats) {
            statsGen = gen;
            PcStats st;
            { std::lock_guard<std::mutex> l(StatsLock()); st = g_stats; }
            st.xenia = true; st.fps = fps;   // the window in front is the one to measure
            int w = 0, h = 0;
            DrawStats(s, st, k < 0.75f ? 0.75f : k, px, w, h);
            const int margin = (int)(14.0f * k);
            const bool right = s.statsCorner == HUD_CORNER_TR || s.statsCorner == HUD_CORNER_BR;
            const bool bottom = s.statsCorner == HUD_CORNER_BL || s.statsCorner == HUD_CORNER_BR;
            const int x = right ? ox + (int)(OVPV_W * k) - margin - w : ox + margin;
            const int y = bottom ? oy + (int)(OVPV_H * k) - margin - h : oy + margin;
            if (w > 0) stats.Show(px, w, h, x, y); else stats.Hide();
        } else {
            stats.Hide();
        }
        Sleep(33);
    }
}

}  // namespace

std::string PcOverlaySettingsPath() { return plat::DataDir() + "pc_overlay_settings.txt"; }

void PcOverlayDefaults(OverlaySettings& s) {
    s.Reset();
    s.showKeys = true; s.showPad = false; s.showStats = true;
    s.statsItems = PC_ST_FPS | PC_ST_CPU | PC_ST_GPU | PC_ST_RAM;
    s.statsCorner = HUD_CORNER_TR;
}

void PcOverlayLoad(OverlaySettings& s) {
    if (!OverlayLoad(PcOverlaySettingsPath().c_str(), s)) PcOverlayDefaults(s);
}

std::mutex& PcOverlayRenderLock() { static std::mutex* m = new std::mutex(); return *m; }

PcStats PcOverlayStats() {
    std::lock_guard<std::mutex> l(StatsLock());
    return g_stats;
}

void PcOverlayStart() {
    static bool started = false;
    if (started) return;
    started = true;
    std::thread(Run).detach();
}

bool PcStatText(const OverlaySettings& s, const PcStats& st, int i, std::string& label, std::string& value) {
    if (!(s.statsItems & (1u << i))) return false;
    char v[48] = "--";
    switch (1 << i) {
    case PC_ST_FPS:
        label = "FPS";
        if (st.xenia && st.fps >= 0.0f) _snprintf(v, sizeof(v) - 1, "%.0f", st.fps);
        break;
    case PC_ST_CPU:
        label = "CPU";
        if (st.cpu >= 0.0f) _snprintf(v, sizeof(v) - 1, "%.0f %%", st.cpu);
        break;
    case PC_ST_GPU:
        label = "GPU";
        if (st.gpu >= 0.0f) _snprintf(v, sizeof(v) - 1, "%.0f %%", st.gpu);
        break;
    case PC_ST_RAM:
        label = L4("RAM", "RAM", "RAM", "RAM");
        if (st.ramTotalGb > 0.0f) _snprintf(v, sizeof(v) - 1, L4("%.1f / %.0f Go", "%.1f / %.0f GB", "%.1f / %.0f GB", "%.1f / %.0f GB"), st.ramUsedGb, st.ramTotalGb);
        break;
    case PC_ST_CLOCK: {
        label = "";
        SYSTEMTIME t;
        GetLocalTime(&t);
        _snprintf(v, sizeof(v) - 1, "%02d:%02d", t.wHour, t.wMinute);
        break;
    }
    default: return false;
    }
    v[sizeof(v) - 1] = 0;
    value = v;
    return true;
}
