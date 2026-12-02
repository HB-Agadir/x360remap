// Live input from the plugin's memory (2026-11-30, tester Kasara: no mouse / keyboard in the
// Studio when the plugin's folder is its own X360R: link). Separate file: XexUtils headers
// (LDR_DATA_TABLE_ENTRY, MmIsAddressValid) stay out of main.cpp, like report_send.cpp.
#include "../XexUtils/src/pch.h"
#include "../XexUtils/src/Kernel.h"
#include "live_input.h"
#include "live_input_read.h"

static bool PageReadable(const void* p) { return MmIsAddressValid(p); }

bool ReadLiveInputJson(const char* pluginName, std::string& out, std::string& found) {
    static const LiveInputBlock* s_block = nullptr;
    static DWORD s_lastTry = 0;
    static bool s_tried = false;
    if (!s_block) {
        const DWORD now = GetTickCount();
        if (s_tried && now - s_lastTry < 2000) return false;
        s_tried = true;
        s_lastTry = now;
        HMODULE h = pluginName && pluginName[0] ? GetModuleHandle(pluginName) : nullptr;
        if (!h) return false;
        // On the console a module handle is its loader entry (XexUtils Detour.cpp does the same).
        const LDR_DATA_TABLE_ENTRY* e = reinterpret_cast<const LDR_DATA_TABLE_ENTRY*>(h);
        s_block = LiFind(static_cast<const unsigned char*>(e->ImageBase), e->SizeOfFullImage, PageReadable);
        if (!s_block) return false;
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
