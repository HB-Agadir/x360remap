#include "pad_profile_win.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <set>

#include "../../X360Remap/mapping.h"
#include "key_capture_win.h"
#include "xenia_games_win.h"

namespace {

// Same order as KeyAction (mapping.h) and as the pad's kActionNames (pad_logic.cpp).
const char* const kActionNames[] = {
    "", "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "L3", "R3", "START", "BACK", "GUIDE",
    "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT",
    "LSTICK_UP", "LSTICK_DOWN", "LSTICK_LEFT", "LSTICK_RIGHT",
    "RSTICK_UP", "RSTICK_DOWN", "RSTICK_LEFT", "RSTICK_RIGHT",
};
const int kActionCount = (int)(sizeof(kActionNames) / sizeof(kActionNames[0]));

// A mouse button's target (a ButtonsReport field) as a pad action name.
const char* ButtonAction(uint8_t ButtonsReport::* field) {
    static const struct { const char* field; const char* action; } kFields[] = {
        { "a_button", "A" }, { "b_button", "B" }, { "x_button", "X" }, { "y_button", "Y" },
        { "l1", "LB" }, { "r1", "RB" }, { "l2", "LT" }, { "r2", "RT" }, { "l3", "L3" }, { "r3", "R3" },
        { "start", "START" }, { "back", "BACK" }, { "xbox", "GUIDE" },
    };
    const char* name = GetButtonFieldName(field);
    if (!name) return nullptr;
    for (size_t i = 0; i < sizeof(kFields) / sizeof(kFields[0]); i++)
        if (strcmp(name, kFields[i].field) == 0) return kFields[i].action;
    return nullptr;
}

void Section(std::string& out, const HidDeviceMapping* kb, const HidDeviceMapping* ms, uint32_t titleId) {
    HidKeyMapEntry keys[MAX_MERGED_KEYS];
    const uint8_t nk = kb ? ResolveEffectiveKeyMap(kb, titleId, keys, MAX_MERGED_KEYS) : GetDefaultKeyMap(keys, MAX_MERGED_KEYS);
    char line[64];
    bool enter = false;
    for (uint8_t i = 0; i < nk; i++) {
        if (keys[i].code == 0x28) enter = true;
        uint16_t scan = 0;
        bool ext = false;
        if (keys[i].action == 0 || keys[i].action >= kActionCount || !ScanFromHidUsage(keys[i].code, &scan, &ext)) continue;
        _snprintf(line, sizeof(line) - 1, "key %X %d %s\n", (unsigned)scan, ext ? 1 : 0, kActionNames[keys[i].action]);
        line[sizeof(line) - 1] = 0;
        out += line;
    }
    if (!enter) out += "key 1C 0 A\n";   // Enter = A, which the plugin always adds (menus)
    HidButtonMapEntry buttons[MAX_MERGED_BUTTONS];
    const uint8_t nb = ms ? ResolveMergedButtonMap(ms, titleId, buttons, MAX_MERGED_BUTTONS) : 0;
    // Pad indices: 0 left, 1 right, 2 middle, 3 / 4 side buttons. The plugin's 3 / 4 are the wheel,
    // which GetAsyncKeyState cannot read: not exported; its side buttons 5 / 6 become 3 / 4.
    const char* mouse[5] = { "RT", "LT", "R3", nullptr, nullptr };   // the plugin's defaults: left, right, middle
    for (uint8_t i = 0; i < nb; i++) {
        const uint8_t idx = buttons[i].idx;
        if (idx < 3) mouse[idx] = ButtonAction(buttons[i].field);
        else if (idx == 5 || idx == 6) mouse[idx - 2] = ButtonAction(buttons[i].field);
    }
    for (int i = 0; i < 5; i++) {
        if (!mouse[i]) continue;
        _snprintf(line, sizeof(line) - 1, "mouse %d %s\n", i, mouse[i]);
        line[sizeof(line) - 1] = 0;
        out += line;
    }
}

}  // namespace

bool ScanFromHidUsage(uint8_t usage, uint16_t* scan, bool* ext) {
    if (!usage) return false;
    for (int e = 0; e < 2; e++)
        for (unsigned s = 1; s < 0x80; s++)
            if (HidUsageFromScan(s, e != 0, 0) == usage) { *scan = (uint16_t)s; *ext = e != 0; return true; }
    return false;
}

std::string BuildPadProfile(const HidDeviceMapping* keyboard, const HidDeviceMapping* mouse) {
    std::string out = "x360remap-pad 1\n# written by X360Remap Studio: the profile of the keyboard and mouse chosen on the Keyboard & mouse page\n[default]\n";
    Section(out, keyboard, mouse, 0);
    std::set<uint32_t> titles;
    const HidDeviceMapping* devs[2] = { keyboard, mouse };
    for (int d = 0; d < 2; d++)
        if (devs[d])
            for (uint8_t i = 0; i < devs[d]->profileCount; i++)
                if (devs[d]->profiles[i].titleId) titles.insert(devs[d]->profiles[i].titleId);
    char head[32];
    for (std::set<uint32_t>::const_iterator it = titles.begin(); it != titles.end(); ++it) {
        _snprintf(head, sizeof(head) - 1, "[title %08X]\n", (unsigned)*it);
        head[sizeof(head) - 1] = 0;
        out += head;
        Section(out, keyboard, mouse, *it);
    }
    return out;
}

bool WritePadProfile(const std::string& xeniaDir, const std::string& text, std::string& err) {
    std::wstring dir = XeniaWide(xeniaDir);
    if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L'\\';
    const std::wstring path = dir + L"x360remap_pad_profile.txt", tmp = path + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) { err = "cannot write in the Xenia folder"; return false; }
    const bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    fclose(f);
    bool moved = false;   // the pad may be reading the file at that instant: try again a few times
    for (int i = 0; ok && i < 5 && !(moved = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0); i++) Sleep(20);
    if (!ok || !moved) {
        DeleteFileW(tmp.c_str());
        err = "cannot replace x360remap_pad_profile.txt";
        return false;
    }
    return true;
}
