// Live input from the plugin's memory (2026-11-30, tester Kasara: no mouse / keyboard in the
// Studio when the plugin's folder is its own X360R: link). Separate file: XexUtils headers
// (LDR_DATA_TABLE_ENTRY, MmIsAddressValid) stay out of main.cpp, like report_send.cpp.
#include "../XexUtils/src/pch.h"
#include "../XexUtils/src/Kernel.h"
#include "live_input.h"
#include "live_input_read.h"

static bool PageReadable(const void* p) { return MmIsAddressValid(p); }

static const LiveInputBlock* s_block = nullptr;

// Looks the block up at most every 2 s until found.
static bool FindLiveBlock(const char* pluginName) {
    static DWORD s_lastTry = 0;
    static bool s_tried = false;
    if (s_block) return true;
    const DWORD now = GetTickCount();
    if (s_tried && now - s_lastTry < 2000) return false;
    s_tried = true;
    s_lastTry = now;
    HMODULE h = pluginName && pluginName[0] ? GetModuleHandle(pluginName) : nullptr;
    if (!h) return false;
    // On the console a module handle is its loader entry (XexUtils Detour.cpp does the same).
    const LDR_DATA_TABLE_ENTRY* e = reinterpret_cast<const LDR_DATA_TABLE_ENTRY*>(h);
    s_block = LiFind(static_cast<const unsigned char*>(e->ImageBase), e->SizeOfFullImage, PageReadable);
    return s_block != nullptr;
}

bool ReadPluginInfo(const char* pluginName, std::string& folder, std::string& drive, std::string& logTail) {
    if (!FindLiveBlock(pluginName)) return false;
    char f[sizeof(s_block->folder) + 1], d[sizeof(s_block->drive) + 1];
    memcpy(f, s_block->folder, sizeof(s_block->folder)); f[sizeof(s_block->folder)] = 0;
    memcpy(d, s_block->drive, sizeof(s_block->drive)); d[sizeof(s_block->drive)] = 0;
    folder = f;
    drive = d;
    logTail = LiCopyTail(s_block);
    return true;
}

bool ReadPluginPorts(const char* pluginName, unsigned int& present, unsigned int& owned) {
    if (!FindLiveBlock(pluginName) || !s_block->portsRead) return false;
    present = s_block->portPresent;
    owned = s_block->portOwned;
    return true;
}

int ReadPluginKeys(const char* pluginName, unsigned int& last, unsigned short* out, int cap) {
    if (!FindLiveBlock(pluginName)) return -1;
    uint32_t l = last;
    const int n = LiTakeKeys(s_block, l, out, cap);
    last = l;
    return n;
}

bool ReadLiveInputJson(const char* pluginName, std::string& out, std::string& found) {
    if (!s_block) {
        if (!FindLiveBlock(pluginName)) return false;
        char buf[96];
        _snprintf(buf, sizeof(buf) - 1, "%s at %p", pluginName, s_block);
        buf[sizeof(buf) - 1] = 0;
        found = buf;
    }
    char json[sizeof(s_block->json) + 1];
    const int n = LiCopy(s_block, json, (int)sizeof(json));
    if (n <= 0) return false;
    out.assign(json, n);
    return true;
}
