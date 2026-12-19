#include "model_win.h"

#include <d3d11.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "imgui.h"

#include "../../application/aurora_library.h"
#include "../../application/config_writer.h"
#include "../../application/donation_links.h"
#include "../../application/console_art.h"
#include "../../application/glossy_assets.h"
#include "../../application/i18n.h"
#include "../../application/overlay_preview.h"
#include "../../application/theme.h"
#include "../../application/ui_glossy.h"
#include "../../application/ui_mapping.h"
#include "../../application/wizard_session.h"
#include "../../X360Remap/camera_learn.h"
#include "../../X360Remap/mapping.h"
#include "../../X360Remap/xbox_pad.h"
#include <xinput.h>

#define STBI_NO_STDIO
#include "../../stb/stb_image.h"

#include "aim_page_win.h"
#include "covers_win.h"
#include "overlay_page_win.h"
#include "games_page_win.h"
#include "ui_kit_win.h"
#include "welcome_win.h"
#include "studio_flow_win.h"
#include "guide_win.h"
#include "preview_bg_win.h"
#include "pad_input_win.h"
#include "key_capture_win.h"
#include "platform_win.h"
#include "ui_win.h"
#include "sync.h"
#include "win_i18n.h"
#include "xenia_play_win.h"
#include "game_tools_win.h"
#include "shared_lines_job_win.h"
#include "pc_overlay_win.h"

// Same number as the plugin and the console Studio (CONTRACT.md, "Version").
const char* const kWinAppVersion = "1.4.3";

namespace {

ID3D11Device* g_device = nullptr;
UiSkinTex     g_glossyTex[GA_COUNT];
UiSkinTex     g_consoleArtTex[CONSOLE_ART_COUNT];
int           g_tab = 0;
bool          g_skipSplash = false;

// ============================================================================
// Working copy of X360Remap.json
//
// g_dynamicMappings (mapping.cpp) is the parsed file. It is reloaded when the
// file changes on disk. "External" changes (pull, open, restore) also reset
// the values being edited on screen; our own saves do not.
// ============================================================================
uint64_t g_cfgStamp = ~0ull;
uint32_t g_cfgGen = 1;        // any reload or own write
uint32_t g_externalGen = 1;   // the file was replaced from outside the pages

void EnsureConfigLoaded() {
    const std::string path = ModelConfigPath();
    const uint64_t stamp = plat::FileStamp(path);
    if (stamp == g_cfgStamp) return;
    g_cfgStamp = stamp;
    if (!LoadMappingsFromFile(path)) ClearDynamicMappings();
    g_cfgGen++;
    g_externalGen++;
}

// ============================================================================
// Devices: the ones the plugin has seen (known_devices.txt), plus the ones
// that only exist in X360Remap.json (a file opened without its console).
// ============================================================================
struct Device {
    uint16_t    vid, pid;
    bool        isMouse;
    std::string name, id;
};
std::vector<Device> g_keyboards, g_mice;
std::vector<KnownDeviceInfo> g_padNames;   // C lines of known_devices.txt (names of the USB controllers)
uint16_t g_kbVid = 0, g_kbPid = 0, g_msVid = 0, g_msPid = 0;
bool     g_kbValid = false, g_msValid = false;

void AddDevice(std::vector<Device>& list, uint16_t vid, uint16_t pid, bool isMouse, const char* name) {
    for (size_t i = 0; i < list.size(); i++)
        if (list[i].vid == vid && list[i].pid == pid) return;
    Device d;
    d.vid = vid; d.pid = pid; d.isMouse = isMouse;
    char buf[64];
    _snprintf(buf, sizeof(buf) - 1, "%04X:%04X", vid, pid); buf[sizeof(buf) - 1] = 0;
    d.id = buf;
    if (name && name[0]) d.name = name;
    else {
        _snprintf(buf, sizeof(buf) - 1, Tr(STR_DEVICE_NAME_UNAVAILABLE_FMT), vid, pid);
        buf[sizeof(buf) - 1] = 0;
        d.name = buf;
    }
    list.push_back(d);
}

// ============================================================================
// Devices plugged into this PC. The user says, for each, whether it is the
// same model as the one on the console: if yes, it is listed with the
// console's devices and its settings go into X360Remap.json under its
// VID:PID; if no, nothing about it ever reaches the console. The answers stay
// on the PC (pc_devices.txt: "VVVV:PPPP:K:Y").
// ============================================================================
std::vector<plat::PcDevice> g_pcDevices;
std::vector<std::string>    g_pcAnswers;       // "VVVV:PPPP:K:Y" / ":N"
bool     g_pcScanWanted = true;
uint32_t g_pcGen = 1;

std::string PcKey(uint16_t vid, uint16_t pid, char kind) {
    char buf[16];
    _snprintf(buf, sizeof(buf) - 1, "%04X:%04X:%c", vid, pid, kind); buf[sizeof(buf) - 1] = 0;
    return buf;
}

int PcAnswer(uint16_t vid, uint16_t pid, char kind) {   // 1 yes, 0 no, -1 not asked
    const std::string key = PcKey(vid, pid, kind) + ":";
    for (size_t i = 0; i < g_pcAnswers.size(); i++)
        if (g_pcAnswers[i].compare(0, key.size(), key) == 0) return g_pcAnswers[i][key.size()] == 'Y' ? 1 : 0;
    return -1;
}

void LoadPcAnswers() {
    static bool loaded = false;
    if (loaded) return;
    loaded = true;
    std::string text;
    plat::ReadWholeFile(plat::DataDir() + "pc_devices.txt", text);
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        while (!line.empty() && (line[line.size() - 1] == '\r' || line[line.size() - 1] == ' ')) line.erase(line.size() - 1);
        if (line.size() == 13 && line[11] == ':' && (line[12] == 'Y' || line[12] == 'N')) g_pcAnswers.push_back(line);
    }
}

// Plugged into this PC right now: its dot is green, it really works here.
bool PcPresent(uint16_t vid, uint16_t pid) {
    for (size_t i = 0; i < g_pcDevices.size(); i++)
        if (g_pcDevices[i].vid == vid && g_pcDevices[i].pid == pid) return true;
    return false;
}

void ScanPcDevicesIfWanted() {
    LoadPcAnswers();
    if (!g_pcScanWanted) return;
    g_pcScanWanted = false;
    g_pcDevices = plat::ListPcDevices();
    g_pcGen++;
}

void RefreshDevices() {
    static uint64_t s_stamp = ~0ull;
    static uint32_t s_gen = 0, s_pcGen = 0;
    static int      s_lang = -1, s_dest = -1;
    const std::string path = plat::WorkFile("known_devices.txt");
    const uint64_t stamp = plat::FileStamp(path);
    const int dest = plat::Settings().destination;
    if (stamp == s_stamp && s_gen == g_cfgGen && s_lang == (int)GetLanguage() && s_pcGen == g_pcGen && s_dest == dest) return;
    s_stamp = stamp; s_gen = g_cfgGen; s_lang = (int)GetLanguage(); s_pcGen = g_pcGen; s_dest = dest;

    g_keyboards.clear();
    g_mice.clear();
    const std::vector<KnownDeviceInfo> known = ListKnownDevices(path.c_str());
    g_padNames.clear();
    for (size_t i = 0; i < known.size(); i++) {
        if (known[i].isPad) { g_padNames.push_back(known[i]); continue; }   // USB controller (C line): its own pill
        AddDevice(known[i].isMouse ? g_mice : g_keyboards, known[i].vid, known[i].pid, known[i].isMouse, known[i].name);
    }
    // PC devices the user said are the same as on the console; all of them when Xenia is a destination.
    for (size_t i = 0; i < g_pcDevices.size(); i++) {
        const plat::PcDevice& d = g_pcDevices[i];
        if (d.kind == 'G' || !StudioListPcDevice(dest, PcAnswer(d.vid, d.pid, d.kind))) continue;
        const std::string name = (d.name.empty() ? std::string() : d.name + " ") + "(PC)";
        AddDevice(d.kind == 'M' ? g_mice : g_keyboards, d.vid, d.pid, d.kind == 'M', name.c_str());
    }
    for (size_t i = 0; i < g_dynamicMappings.size(); i++) {
        const HidDeviceMapping& m = g_dynamicMappings[i];
        if (m.keyMapCount > 0) AddDevice(g_keyboards, m.vendorId, m.productId, false, nullptr);
        const bool mouseLike = m.mouseSensitivity != 0 || m.deadzone != 0 || m.antiDeadzone != 0 || m.smoothingMs != 0 ||
                               m.countsPerCm > 0.0f || m.profileCount > 0 || m.adsSensitivity != 0 ||
                               (m.buttonMapCount > 0 && m.axisMapCount == 0);
        if (mouseLike) AddDevice(g_mice, m.vendorId, m.productId, true, nullptr);
    }
}

int IndexOf(const std::vector<Device>& list, uint16_t vid, uint16_t pid) {
    for (size_t i = 0; i < list.size(); i++)
        if (list[i].vid == vid && list[i].pid == pid) return (int)i;
    return -1;
}

void NoDeviceToast() {
    plat::Toast("%s", L4("Aucun périphérique connu : connecte-toi à la console d'abord",
                         "No known device: connect to the console first",
                         "Ningún dispositivo conocido: conéctate primero a la consola",
                         "Nenhum dispositivo conhecido: conecte-se ao console primeiro"));
}

// ============================================================================
// Mouse settings being edited (same fields as application/main.cpp)
// ============================================================================
int   g_mouseSensitivity = 10000, g_mouseDeadzone = 0, g_mouseAntiDeadzone = 0;
int   g_mouseAntiDeadzoneY = 0, g_mouseSmoothing = 0;
bool  g_mouseInvertY = false;
float g_mouseCountsPerCm = 0.0f;
int   g_btnLeft = 0, g_btnRight = 0, g_btnMiddle = 0, g_wheelFwd = 0, g_wheelBack = 0;
int   g_sideFront = 0, g_sideBack = 0;   // side buttons (1.4.2): buttonMap idx 5 / 6

struct MouseButtonTarget { StrId labelId; const char* fieldName; };
const MouseButtonTarget kMouseButtonTargets[] = {
    { STR_SETTINGS_TARGET_DEFAULT, nullptr },
    { STR_SETTINGS_TARGET_A, "a_button" }, { STR_SETTINGS_TARGET_B, "b_button" },
    { STR_SETTINGS_TARGET_X, "x_button" }, { STR_SETTINGS_TARGET_Y, "y_button" },
    { STR_SETTINGS_TARGET_LB, "l1" }, { STR_SETTINGS_TARGET_RB, "r1" },
    { STR_SETTINGS_TARGET_LT, "l2" }, { STR_SETTINGS_TARGET_RT, "r2" },
    { STR_SETTINGS_TARGET_L3, "l3" }, { STR_SETTINGS_TARGET_R3, "r3" },
    { STR_SETTINGS_TARGET_START, "start" }, { STR_SETTINGS_TARGET_BACK, "back" },
    { STR_SETTINGS_TARGET_DPAD_UP, "dpad_up" }, { STR_SETTINGS_TARGET_DPAD_DOWN, "dpad_down" },
    { STR_SETTINGS_TARGET_DPAD_LEFT, "dpad_left" }, { STR_SETTINGS_TARGET_DPAD_RIGHT, "dpad_right" },
};
const int kMouseButtonTargetCount = (int)(sizeof(kMouseButtonTargets) / sizeof(kMouseButtonTargets[0]));
const int kMouseButtonTargetBadge[] = {
    -1,
    GA_KP_A_S, GA_KP_B_S, GA_KP_X_S, GA_KP_Y_S,
    GA_KP_LB_S, GA_KP_RB_S, GA_KP_LT_S, GA_KP_RT_S, GA_KP_L3_S, GA_KP_R3_S,
    GA_KP_START_S, GA_KP_BACK_S,
    GA_KP_DUP_S, GA_KP_DDOWN_S, GA_KP_DLEFT_S, GA_KP_DRIGHT_S,
};
typedef char kBadgeTableSameLength[
    (sizeof(kMouseButtonTargetBadge) / sizeof(kMouseButtonTargetBadge[0]) ==
     sizeof(kMouseButtonTargets) / sizeof(kMouseButtonTargets[0])) ? 1 : -1];

int FindMouseButtonTargetIndex(uint8_t ButtonsReport::* field) {
    const char* name = GetButtonFieldName(field);
    if (!name) return 0;
    for (int i = 1; i < kMouseButtonTargetCount; i++)
        if (strcmp(kMouseButtonTargets[i].fieldName, name) == 0) return i;
    return 0;
}

void LoadMouseEditor() {
    g_mouseSensitivity = 10000; g_mouseDeadzone = 0; g_mouseAntiDeadzone = 0;
    g_mouseAntiDeadzoneY = 0; g_mouseSmoothing = 0; g_mouseInvertY = false; g_mouseCountsPerCm = 0.0f;
    g_btnLeft = g_btnRight = g_btnMiddle = g_wheelFwd = g_wheelBack = g_sideFront = g_sideBack = 0;
    if (!g_msValid) return;
    const HidDeviceMapping* m = FindMapping(g_msVid, g_msPid);
    if (!m) return;
    if (m->mouseSensitivity > 0) g_mouseSensitivity = m->mouseSensitivity;
    g_mouseInvertY = m->invertMouseY;
    g_mouseDeadzone = m->deadzone;
    g_mouseAntiDeadzone = m->antiDeadzone;
    g_mouseAntiDeadzoneY = m->antiDeadzoneY;
    g_mouseSmoothing = m->smoothingMs;
    g_mouseCountsPerCm = m->countsPerCm;
    for (uint8_t i = 0; i < m->buttonMapCount; i++) {
        const HidButtonMapEntry& e = m->buttonMap[i];
        int* dst = e.idx == 0 ? &g_btnLeft : e.idx == 1 ? &g_btnRight : e.idx == 2 ? &g_btnMiddle
                 : e.idx == 3 ? &g_wheelFwd : e.idx == 4 ? &g_wheelBack
                 : e.idx == 5 ? &g_sideFront : e.idx == 6 ? &g_sideBack : nullptr;
        if (dst) *dst = FindMouseButtonTargetIndex(e.field);
    }
}

bool SaveMouseButtonBindings() {
    std::vector<MouseButtonBinding> bindings;
    const int sel[7] = { g_btnLeft, g_btnRight, g_btnMiddle, g_wheelFwd, g_wheelBack, g_sideFront, g_sideBack };
    for (uint8_t i = 0; i < 7; i++) {
        if (sel[i] < 0 || sel[i] >= kMouseButtonTargetCount) continue;
        if (!kMouseButtonTargets[sel[i]].fieldName) continue;   // "Default"
        MouseButtonBinding b;
        b.idx = i;
        b.fieldName = kMouseButtonTargets[sel[i]].fieldName;
        bindings.push_back(b);
    }
    const bool ok = ApplyMouseButtonMapping(g_msVid, g_msPid, bindings, ModelConfigPath().c_str());
    ModelOwnWriteDone();
    plat::Log(ok ? "mouse buttons saved (%d custom entries)" : "FAILED to save mouse buttons", (int)bindings.size());
    return ok;
}

void SavedToast(bool ok) {
    plat::Toast("%s", ok ? L4("Enregistré sur le PC - « Envoyer » pour la console", "Saved on the PC - \"Send\" for the console",
                              "Guardado en el PC - «Enviar» para la consola", "Salvo no PC - \"Enviar\" para o console")
                         : L4("ÉCHEC de l'enregistrement", "Saving FAILED", "ERROR al guardar", "FALHA ao salvar"));
}

// ============================================================================
// Key grid: what each controller button is bound to
// ============================================================================
const char* ShortActionLabel(uint8_t action) {
    switch (action) {
        case KEYACT_A:  return "A";      case KEYACT_B:  return "B";
        case KEYACT_X:  return "X";      case KEYACT_Y:  return "Y";
        case KEYACT_LB: return "LB";     case KEYACT_RB: return "RB";
        case KEYACT_LT: return "LT";     case KEYACT_RT: return "RT";
        case KEYACT_L3: return "L3";     case KEYACT_R3: return "R3";
        case KEYACT_START: return "START"; case KEYACT_BACK: return "BACK"; case KEYACT_GUIDE: return "XBOX";
        case KEYACT_DPAD_UP: return "D-Up";       case KEYACT_DPAD_DOWN: return "D-Down";
        case KEYACT_DPAD_LEFT: return "D-Left";   case KEYACT_DPAD_RIGHT: return "D-Right";
        case KEYACT_LSTICK_UP: return "L-Up";     case KEYACT_LSTICK_DOWN: return "L-Down";
        case KEYACT_LSTICK_LEFT: return "L-Left"; case KEYACT_LSTICK_RIGHT: return "L-Right";
        case KEYACT_RSTICK_UP: return "R-Up";     case KEYACT_RSTICK_DOWN: return "R-Down";
        case KEYACT_RSTICK_LEFT: return "R-Left"; case KEYACT_RSTICK_RIGHT: return "R-Right";
        default: return nullptr;
    }
}

// Shows what the keyboard REALLY does on the console (same resolution as the
// plugin: default layout, the device's own keys on top, keypad preset), not
// only the keys stored in the file - an untouched button shows its default key
// instead of an empty cell.
void BuildGrid(std::vector<UiGridEntry>& out, std::vector<std::string>& labels, std::vector<std::string>& keys) {
    const std::vector<AssistantStep> steps = DefaultKeyboardWizardSteps();
    HidKeyMapEntry eff[MAX_MERGED_KEYS];
    // No keyboard known: nothing is shown as bound (an empty-state panel
    // explains why, see DrawMappingPage). Showing a layout here would be
    // showing the settings of a device that does not exist.
    uint8_t n = 0;
    bool keypad = false;
    if (g_kbValid) {
        n = ResolveEffectiveKeyMap(FindMapping(g_kbVid, g_kbPid), 0, eff, MAX_MERGED_KEYS);
        keypad = IsKnownKeypad(g_kbVid, g_kbPid);
        if (keypad) n = AddKeypadPreset(g_kbVid, g_kbPid, eff, n, MAX_MERGED_KEYS);
    }
    labels.clear(); keys.clear(); out.clear();
    labels.reserve(steps.size()); keys.reserve(steps.size());
    for (size_t i = 0; i < steps.size(); i++) {
        const char* s = ShortActionLabel(steps[i].action);
        labels.push_back(s ? s : steps[i].label);
        std::string key = "-";
        // Last match wins: the device's own entries come after the defaults.
        for (uint8_t k = 0; k < n; k++) {
            if (eff[k].action != steps[i].action) continue;
            char buf[24];
            const char* pad = keypad ? KeypadKeyLabel(eff[k].code) : nullptr;
            key = pad ? pad : HidKeyLabel(eff[k].code, buf, sizeof(buf));
        }
        keys.push_back(key);
    }
    for (size_t i = 0; i < steps.size(); i++) {
        UiGridEntry e;
        e.button = labels[i].c_str();
        e.key = keys[i].c_str();
        out.push_back(e);
    }
}

// ============================================================================
// Key capture: the 21-step assistant and "one click, one key"
// The sessions are the console ones (WizardSession); only the source of the
// key code differs: the PC keyboard instead of input_state.json.
// ============================================================================
WizardSession* g_wizard = nullptr;
WizardSession* g_manual = nullptr;
int  g_manualIndex = -1;
bool g_wizardSaveAttempted = false, g_wizardSaveOk = false;
bool g_wizardJustStarted = false, g_manualJustStarted = false;

// "Hold 3 seconds to skip": the sessions count calls, one per frame.
uint32_t HoldTicks() {
    const float fps = ImGui::GetIO().Framerate;
    const float ticks = (fps > 20.0f && fps < 500.0f ? fps : 60.0f) * 3.0f;
    return (uint32_t)ticks;
}

void UpdateWizardModel(UiMappingModel& m) {
    if (!g_wizard) { m.wizardActive = false; return; }
    int32_t code = KeyCaptureHeldCode();
    // Release first: the key that started the capture may still be held.
    static bool s_armed = false;
    if (g_wizardJustStarted) { g_wizardJustStarted = false; s_armed = false; }
    if (!s_armed) {
        if (code == MappingAssistant::NO_CODE) s_armed = true;
        code = MappingAssistant::NO_CODE;
    }
    if (code == 0x29) g_wizard->Cancel();   // Esc

    std::string prompt, message;
    g_wizard->Tick(code, &prompt, &message);

    m.wizardActive       = true;
    m.wizardStepIndex    = (int)g_wizard->CurrentStepIndex();
    m.wizardStepTotal    = (int)g_wizard->TotalSteps();
    m.wizardResultsCount = (int)g_wizard->ResultsCount();
    m.wizardNoKeyboard   = false;
    m.wizardComplete     = false;
    m.wizardCancelled    = false;

    static char s_prompt[128], s_message[192];
    if (!prompt.empty()) {
        _snprintf(s_prompt, sizeof(s_prompt) - 1, Tr(STR_WIZARD_PRESS_KEY_FOR_FMT), prompt.c_str());
        s_prompt[sizeof(s_prompt) - 1] = '\0';
        m.wizardPrompt = s_prompt;
    } else m.wizardPrompt = nullptr;
    if (!message.empty()) {
        _snprintf(s_message, sizeof(s_message) - 1, "%s", message.c_str());
        s_message[sizeof(s_message) - 1] = '\0';
        m.wizardMessage = s_message;
    } else m.wizardMessage = nullptr;

    if (g_wizard->IsComplete()) {
        m.wizardComplete = true;
        if (!g_wizardSaveAttempted) {
            g_wizardSaveAttempted = true;
            g_wizardSaveOk = g_wizard->SaveResult(ModelConfigPath().c_str());
            ModelOwnWriteDone();
            plat::Log(g_wizardSaveOk ? "keyboard wizard: %d keys saved" : "keyboard wizard: FAILED to save (%d keys)",
                      (int)g_wizard->ResultsCount());
            SavedToast(g_wizardSaveOk);
        }
        m.wizardSaveOk = g_wizardSaveOk;
    } else if (g_wizard->WasCancelled()) {
        m.wizardCancelled = true;
    }
}

void EndManual(UiMappingModel& m) {
    delete g_manual;
    g_manual = nullptr;
    g_manualIndex = -1;
    m.manualCaptureIndex = -1;
    m.manualPrompt = nullptr;
    m.manualMessage = nullptr;
}

void UpdateManualModel(UiMappingModel& m) {
    m.manualMode = true;   // on the PC a click on a cell always starts a capture
    m.manualNoKeyboard = false;
    if (!g_manual) {
        m.manualCaptureIndex = -1;
        m.manualPrompt = nullptr;
        m.manualMessage = nullptr;
        return;
    }
    int32_t code = KeyCaptureHeldCode();
    static bool s_armed = false;
    if (g_manualJustStarted) { g_manualJustStarted = false; s_armed = false; }
    if (!s_armed) {
        if (code == MappingAssistant::NO_CODE) s_armed = true;
        code = MappingAssistant::NO_CODE;
    }
    if (code == 0x29) g_manual->Cancel();   // Esc

    std::string prompt, message;
    g_manual->Tick(code, &prompt, &message);
    m.manualCaptureIndex = g_manualIndex;

    static char s_prompt[128], s_message[192];
    if (!prompt.empty()) {
        _snprintf(s_prompt, sizeof(s_prompt) - 1, Tr(STR_WIZARD_PRESS_KEY_FOR_FMT), prompt.c_str());
        s_prompt[sizeof(s_prompt) - 1] = '\0';
        m.manualPrompt = s_prompt;
    } else m.manualPrompt = nullptr;
    if (!message.empty()) {
        _snprintf(s_message, sizeof(s_message) - 1, "%s", message.c_str());
        s_message[sizeof(s_message) - 1] = '\0';
        m.manualMessage = s_message;
    } else m.manualMessage = nullptr;

    if (g_manual->IsComplete()) {
        const std::vector<AssistantResult>& results = g_manual->Results();
        bool ok = false;
        if (!results.empty()) {
            HidKeyMapEntry entry;
            entry.code = (uint8_t)results[0].code;
            entry.action = results[0].action;
            ok = ApplyKeyboardMappingEntry(g_kbVid, g_kbPid, entry, ModelConfigPath().c_str());
            ModelOwnWriteDone();
            plat::Log(ok ? "key 0x%02X bound to action %d" : "FAILED to bind key 0x%02X to action %d",
                      (unsigned)entry.code, (int)entry.action);
            SavedToast(ok);
        }
        EndManual(m);
    } else if (g_manual->WasCancelled()) {
        EndManual(m);
    }
}

// Empty state drawn over a part of a shared page (design coordinates of the
// 1280x720 layout): says why there is nothing here and what to do. Rule: no
// placeholder device, no sample value - when there is nothing real to show,
// say so.
void EmptyStatePanel(float pageW, float x, float y, float w, float h, const char* title, const char* text) {
    const float k = pageW / 1280.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a(x * k, y * k), b((x + w) * k, (y + h) * k);
    dl->AddRectFilled(a, b, IM_COL32(8, 14, 24, 244), 6.0f * k);
    dl->AddRect(a, b, IM_COL32(108, 162, 222, 150), 6.0f * k, ImDrawCornerFlags_All, 1.0f);
    ImFont* ft = g_fontGBodyM ? g_fontGBodyM : ImGui::GetFont();
    ImFont* fb = g_fontGBody ? g_fontGBody : ImGui::GetFont();
    const float pad = 18.0f * k, wrap = w * k - pad * 2.0f;
    const float ts = 25.0f * k, bs = 22.0f * k;
    const ImVec2 tsz = ft->CalcTextSizeA(ts, FLT_MAX, wrap, title);
    const ImVec2 bsz = fb->CalcTextSizeA(bs, FLT_MAX, wrap, text);
    float cy = (a.y + b.y) * 0.5f - (tsz.y + 10.0f * k + bsz.y) * 0.5f;
    dl->AddText(ft, ts, ImVec2(a.x + pad, cy), IM_COL32(245, 211, 90, 255), title, nullptr, wrap);
    cy += tsz.y + 10.0f * k;
    dl->AddText(fb, bs, ImVec2(a.x + pad, cy), IM_COL32(200, 211, 224, 255), text, nullptr, wrap);
}

const char* HowToGetDevices() {
    return consync::State() == consync::LINK_CONNECTED
        ? L4("Branche-le sur la console (pas sur le PC), attends quelques secondes, puis clique « Recevoir ».",
             "Plug it into the console (not the PC), wait a few seconds, then click \"Receive\".",
             "Conéctalo a la consola (no al PC), espera unos segundos y pulsa «Recibir».",
             "Conecte-o ao console (não ao PC), aguarde alguns segundos e clique em \"Receber\".")
        : L4("La liste vient de la console : connecte-toi (en bas à gauche), ou ouvre un X360Remap.json avec « Fichier ».",
             "The list comes from the console: connect (bottom left), or open an X360Remap.json with \"File\".",
             "La lista viene de la consola: conéctate (abajo a la izquierda) o abre un X360Remap.json con «Archivo».",
             "A lista vem do console: conecte-se (canto inferior esquerdo) ou abra um X360Remap.json em \"Arquivo\".");
}

// ============================================================================
// USB controllers plugged into the console (2026-11-18, HB: "like the console
// Studio"): one pill each in the device bar, and the shared controller page
// (buttons, sticks, macros). The list comes from the plugin's status; a button
// is caught when the same controller is plugged into this PC (winmm button n =
// HID idx n, pad_input_win.h), the console sends no live input to the PC.
// ============================================================================
int      g_padView = -1;
int      g_padWanted = -1;   // --open=pad: opened once the status lists it
int      s_padCount = 0;
uint16_t s_padVid[8], s_padPid[8];
char     s_padIdText[8][24];
char     s_padName[8][48];
UiDeviceEntry s_padEntries[8];
int      s_padPcOnly = -1;   // index of the controller plugged into this PC only, -1 = none

// Guided stick capture of a new controller the SDL list does not know (2026-12-12): one axis
// per step, caught from its HID reports when it moves (plat::PcPadAxisLive / PickMovedAxis).
const char* const kAxStep[6][4] = {
    { "1/6  Pousse le stick gauche \xC3\xA0 droite", "1/6  Push the left stick right", "1/6  Empuja el stick izquierdo a la derecha", "1/6  Empurre o anal\xC3\xB3gico esquerdo para a direita" },
    { "2/6  Pousse le stick gauche vers le haut", "2/6  Push the left stick up", "2/6  Empuja el stick izquierdo hacia arriba", "2/6  Empurre o anal\xC3\xB3gico esquerdo para cima" },
    { "3/6  Pousse le stick droit \xC3\xA0 droite", "3/6  Push the right stick right", "3/6  Empuja el stick derecho a la derecha", "3/6  Empurre o anal\xC3\xB3gico direito para a direita" },
    { "4/6  Pousse le stick droit vers le haut", "4/6  Push the right stick up", "4/6  Empuja el stick derecho hacia arriba", "4/6  Empurre o anal\xC3\xB3gico direito para cima" },
    { "5/6  Appuie \xC3\xA0 fond sur la g\xC3\xA2" "chette gauche", "5/6  Pull the left trigger all the way", "5/6  Aprieta el gatillo izquierdo a fondo", "5/6  Aperte o gatilho esquerdo at\xC3\xA9 o fim" },
    { "6/6  Appuie \xC3\xA0 fond sur la g\xC3\xA2" "chette droite", "6/6  Pull the right trigger all the way", "6/6  Aprieta el gatillo derecho a fondo", "6/6  Aperte o gatilho direito at\xC3\xA9 o fim" },
};
// Output field of each step (LX = x, LY = y, RX = z, RY = rz, LT = rx, RT = ry).
int16_t ButtonsReport::* const kAxField[6] = { &ButtonsReport::x, &ButtonsReport::y, &ButtonsReport::z,
                                               &ButtonsReport::rz, &ButtonsReport::rx, &ButtonsReport::ry };
int s_axStep = -1;                       // -1 = not capturing
bool s_axRelease = false;                // an axis was caught: wait for it to come back
uint16_t s_axHeld = 0, s_axVid = 0, s_axPid = 0;
std::vector<plat::PcAxisValue> s_axBase;
std::vector<uint16_t> s_axTaken;
HidAxisMapEntry s_axes[6];
int s_axN = 0;                           // axes caught for s_axVid:s_axPid

void AxCaptureStop() { s_axStep = -1; plat::PcPadAxisClose(); }

void AxCaptureTick() {
    if (s_axStep < 0) return;
    std::vector<plat::PcAxisValue> now;
    if (!plat::PcPadAxisLive(s_axVid, s_axPid, now)) {
        AxCaptureStop();
        plat::Toast("%s", L4("Manette introuvable sur ce PC", "Controller not found on this PC", "Mando no encontrado en este PC", "Controle n\xC3\xA3o encontrado neste PC"));
        return;
    }
    if (s_axBase.empty()) { s_axBase = now; return; }
    if (s_axRelease) {   // next step once the caught axis is back near where it started
        for (size_t i = 0; i < now.size(); i++)
            for (size_t j = 0; j < s_axBase.size(); j++)
                if (now[i].usage == s_axHeld && s_axBase[j].usage == s_axHeld && fabsf(now[i].v - s_axBase[j].v) < 0.2f) s_axRelease = false;
        if (!s_axRelease) { s_axStep++; s_axBase = now; }
    } else if (const uint16_t u = plat::PickMovedAxis(s_axBase, now, s_axTaken)) {
        s_axes[s_axN].usage = u; s_axes[s_axN].field = kAxField[s_axStep]; s_axN++;
        s_axTaken.push_back(u); s_axHeld = u; s_axRelease = true;
    }
    if (s_axStep >= 6) AxCaptureStop();
}

// The entry of a controller the console has not written yet, created before its first save:
// the axes caught above, else the ones its HID descriptor gives (SDL list roles or defaults).
bool EnsurePadEntryWin(GlossyPadModel& pm, uint16_t vid, uint16_t pid) {
    if (!pm.newFromPc) return true;
    HidAxisMapEntry axes[6];
    const bool caught = s_axN > 0 && s_axVid == vid && s_axPid == pid;
    const int n = caught ? s_axN : plat::PadEntryAxes(vid, pid, plat::PcPadAxisUsages(vid, pid), axes);
    if (!CreatePadEntry(vid, pid, caught ? s_axes : axes, n, ModelConfigPath().c_str())) return false;
    pm.hasEntry = pm.hasAxes = true;
    pm.newFromPc = false;
    plat::Log("pad %04X:%04X entry created from the PC (%d axes%s)", vid, pid, n, caught ? ", caught" : "");
    return true;
}

// Original Xbox 360 controllers (kind "xbox" in the status, 2026-11-28) come first.
void CollectPadsWin() {
    s_padCount = consync::ConsolePluggedPads(s_padVid, s_padPid, 8);
    for (int n = 0; n < s_padCount; n++) {
        const bool xbox = IsXboxPadId(s_padVid[n], s_padPid[n]);
        if (xbox) _snprintf(s_padIdText[n], sizeof(s_padIdText[n]) - 1, "%s", Tr(STR_PAD_TAG_ORIG));
        else      _snprintf(s_padIdText[n], sizeof(s_padIdText[n]) - 1, "%04X:%04X", s_padVid[n], s_padPid[n]);
        s_padIdText[n][sizeof(s_padIdText[n]) - 1] = '\0';
        const char* nm = Tr(STR_PAD_USB);
        for (size_t k = 0; !xbox && k < g_padNames.size(); k++)
            if (g_padNames[k].vid == s_padVid[n] && g_padNames[k].pid == s_padPid[n] && g_padNames[k].name[0]) { nm = g_padNames[k].name; break; }
        if (xbox) _snprintf(s_padName[n], sizeof(s_padName[n]) - 1, Tr(STR_PAD_XBOX_FMT), (int)(s_padPid[n] - XBOX_PAD_PID_BASE) + 1);
        else      _snprintf(s_padName[n], sizeof(s_padName[n]) - 1, "%s", nm);
        s_padName[n][sizeof(s_padName[n]) - 1] = '\0';
        s_padEntries[n].name = s_padName[n];
        s_padEntries[n].id = s_padIdText[n];
        s_padEntries[n].active = true;
        s_padEntries[n].xbox = xbox;
    }
    // Same name twice (two identical pads): number them in the plugin's order.
    for (int a = 0; a < s_padCount; a++) {
        int rank = 0, same = 0;
        for (int b = 0; b < s_padCount; b++)
            if (!strcmp(s_padName[a], s_padName[b])) { same++; if (b < a) rank++; }
        if (same < 2) continue;
        char tmp[48];
        _snprintf(tmp, sizeof(tmp) - 1, "%.40s %d", s_padName[a], rank + 1);
        tmp[sizeof(tmp) - 1] = '\0';
        strcpy(s_padName[a], tmp);
    }
    // A USB controller plugged into this PC that the console does not list (2026-12-12): its own
    // pill, so it can be set up from the PC. Xbox controllers (045E) are the console's own.
    s_padPcOnly = -1;
    PcPadRaw raw;
    if (s_padCount < 8 && ReadPcPad(raw) && raw.vid != 0x045E) {
        bool listed = false;
        for (int n = 0; n < s_padCount; n++) listed = listed || (s_padVid[n] == raw.vid && s_padPid[n] == raw.pid);
        if (!listed) {
            const int n = s_padPcOnly = s_padCount++;
            s_padVid[n] = raw.vid; s_padPid[n] = raw.pid;
            _snprintf(s_padIdText[n], sizeof(s_padIdText[n]) - 1, "%04X:%04X PC", raw.vid, raw.pid);
            s_padIdText[n][sizeof(s_padIdText[n]) - 1] = '\0';
            _snprintf(s_padName[n], sizeof(s_padName[n]) - 1, "%s", raw.name.empty() ? Tr(STR_PAD_USB) : raw.name.c_str());
            s_padName[n][sizeof(s_padName[n]) - 1] = '\0';
            s_padEntries[n].name = s_padName[n];
            s_padEntries[n].id = s_padIdText[n];
            s_padEntries[n].active = true;
            s_padEntries[n].xbox = false;
        }
    }
    if (g_padWanted >= 0 && g_padWanted < s_padCount) { g_padView = g_padWanted; g_padWanted = -1; }
    if (g_padView >= s_padCount) g_padView = -1;   // unplugged: back to the keyboard & mouse page
}

// Controller page saves (2026-11-28): the buttons with the device's macros, and the
// macros shown for the chosen game (pm.gameTitle 0 = the device's own).
static PadMacro s_winDevMacros[PAD_MACROS_MAX_CFG];
static int      s_winDevMacroCount = 0;

static bool SavePadButtonsWin(const GlossyPadModel& pm, uint16_t vid, uint16_t pid) {
    static PadMacro macros[PAD_MACROS_MAX_CFG];
    for (int i = 0; i < pm.macroCount; i++) {
        macros[i].btn = pm.macros[i].btn;
        macros[i].stepCount = pm.macros[i].stepCount;
        macros[i].repeat = pm.macros[i].repeat;
        for (int s = 0; s < pm.macros[i].stepCount; s++) { macros[i].steps[s].mask = pm.macros[i].steps[s].mask; macros[i].steps[s].ms = pm.macros[i].steps[s].ms; }
    }
    const std::string cfg = ModelConfigPath();
    if (pm.gameTitle == 0) {
        s_winDevMacroCount = pm.macroCount;
        for (int i = 0; i < pm.macroCount; i++) s_winDevMacros[i] = macros[i];
        return ApplyPadButtons(vid, pid, pm.btnIdx, macros, pm.macroCount, cfg.c_str());
    }
    return ApplyPadButtons(vid, pid, pm.btnIdx, s_winDevMacros, s_winDevMacroCount, cfg.c_str()) &&
           ApplyPadMacrosForGame(vid, pid, pm.gameTitle, macros, pm.macroCount, cfg.c_str());
}

// An Xbox 360 controller plugged into this PC (XInput): held cells, for the page of an original controller.
static bool ReadPcXboxCells(uint32_t& cells) {
    for (DWORD i = 0; i < 4; i++) {
        XINPUT_STATE st;
        if (XInputGetState(i, &st) != ERROR_SUCCESS) continue;
        XPad xp;
        xp.buttons = st.Gamepad.wButtons; xp.lt = st.Gamepad.bLeftTrigger; xp.rt = st.Gamepad.bRightTrigger;
        xp.lx = st.Gamepad.sThumbLX; xp.ly = st.Gamepad.sThumbLY; xp.rx = st.Gamepad.sThumbRX; xp.ry = st.Gamepad.sThumbRY;
        cells = XPadCells(xp);
        return true;
    }
    return false;
}

void DrawPadPageWin(float w, float h) {
    static GlossyPadModel pm;
    static int s_loadedFor = -2;
    static uint16_t s_loadedVid = 0, s_loadedPid = 0;
    static uint32_t s_loadedGen = 0;
    static double s_saveButtonsAt = -1.0, s_saveStickAt = -1.0;
    const double now = ImGui::GetTime();
    CollectPadsWin();
    if (g_padView < 0) return;
    const uint16_t vid = s_padVid[g_padView], pid = s_padPid[g_padView];

    // (Re)load: another pad, a pull from the console, or no entry written by the plugin yet.
    static double s_lastLoad = 0.0;
    static bool s_keepGame = false;
    const bool isXbox = IsXboxPadId(vid, pid);
    if ((vid != s_loadedVid || pid != s_loadedPid) && !s_keepGame) { pm.gameTitle = 0; pm.gameLabel = 0; }
    if (vid != s_loadedVid || pid != s_loadedPid || s_loadedGen != g_cfgGen || s_keepGame ||
        (!isXbox && !(pm.hasEntry && pm.hasAxes) && !pm.newFromPc && now - s_lastLoad > 1.0)) {
        s_keepGame = false;
        static PadConfig pc;   // 8 KB: not on the stack
        ReadPadConfig(vid, pid, pc, ModelConfigPath().c_str());
        s_winDevMacroCount = pc.macroCount;
        for (int i = 0; i < pc.macroCount; i++) s_winDevMacros[i] = pc.macros[i];
        if (pm.gameTitle != 0) {
            int n = 0;
            ReadPadMacrosForGame(vid, pid, pm.gameTitle, pc.macros, &n, ModelConfigPath().c_str());
            pc.macroCount = n;
        }
        pm.hasEntry = pc.hasEntry; pm.hasAxes = pc.hasAxes;
        for (int i = 0; i < PAD_CELLS; i++) pm.btnIdx[i] = pc.btnIdx[i];
        pm.invertRY = pc.invertRY;
        pm.deadzone = pc.deadzone > 10000 ? 10000 : pc.deadzone;
        pm.macroCount = pc.macroCount;
        for (int i = 0; i < pc.macroCount; i++) {
            pm.macros[i].btn = pc.macros[i].btn;
            pm.macros[i].stepCount = pc.macros[i].stepCount;
            pm.macros[i].repeat = pc.macros[i].repeat;
            for (int s = 0; s < pc.macros[i].stepCount; s++) { pm.macros[i].steps[s].mask = pc.macros[i].steps[s].mask; pm.macros[i].steps[s].ms = pc.macros[i].steps[s].ms; }
        }
        pm.captureCell = -1; pm.wizard = false;
        if (vid != s_loadedVid || pid != s_loadedPid) {
            pm.editMacro = -1; pm.recording = pm.testing = pm.capTrigger = false;
            static bool s_firstTimeShown = false;
            const std::string seen = plat::DataDir() + "pad_tutorial_seen.txt";
            if (isXbox && !s_firstTimeShown && GetFileAttributesA(seen.c_str()) == INVALID_FILE_ATTRIBUTES) {
                s_firstTimeShown = true;
                pm.showFirstTime = true;
            }
        }
        s_loadedVid = vid; s_loadedPid = pid; s_loadedFor = g_padView; s_loadedGen = g_cfgGen;
        s_lastLoad = now;
    }
    pm.pads = s_padEntries; pm.padCount = s_padCount; pm.sel = g_padView;
    pm.hasKeyboard = pm.hasMouse = true;   // both pills lead back to the keyboard & mouse page
    pm.pluginAlive = consync::State() == consync::LINK_CONNECTED;
    pm.appVersion = kWinAppVersion;
    pm.isXbox = isXbox;
    pm.xboxSlot = isXbox ? (int)(pid - XBOX_PAD_PID_BASE) : 0;
    pm.playersMerged = consync::ConsolePlayersMerged() ? 1 : 0;
    if (isXbox) {   // live buttons: an Xbox 360 controller plugged into this PC
        uint32_t cells = 0;
        pm.hasLive = ReadPcXboxCells(cells);
        pm.liveMask = cells;
    } else {        // live buttons: the same controller plugged into this PC
        PcPadRaw raw;
        const bool live = ReadPcPad(raw) && raw.vid == vid && raw.pid == pid;
        pm.hasLive = live;
        pm.liveMask = live ? raw.buttons : 0;
    }

    pm.newFromPc = !isXbox && !(pm.hasEntry && pm.hasAxes) && pm.hasLive;
    if (s_axStep >= 0 && (s_axVid != vid || s_axPid != pid)) AxCaptureStop();
    AxCaptureTick();
    const bool unknown = pm.newFromPc && !FindKnownController(vid, pid);
    const bool caught = s_axN > 0 && s_axVid == vid && s_axPid == pid;
    pm.axisPrompt = s_axStep >= 0 ? L4(kAxStep[s_axStep][0], kAxStep[s_axStep][1], kAxStep[s_axStep][2], kAxStep[s_axStep][3]) : 0;
    pm.axisButton = !unknown ? 0
                  : s_axStep >= 0 ? L4("Passer cette \xC3\xA9tape", "Skip this step", "Saltar este paso", "Pular esta etapa")
                  : caught ? L4("Sticks r\xC3\xA9gl\xC3\xA9s : refaire", "Sticks set: redo", "Sticks listos: rehacer", "Anal\xC3\xB3gicos prontos: refazer")
                           : L4("R\xC3\xA9gler les sticks et g\xC3\xA2" "chettes", "Set up sticks and triggers", "Ajustar sticks y gatillos", "Ajustar anal\xC3\xB3gicos e gatilhos");

    pm.shareButton = (!isXbox && pm.hasEntry && pm.hasAxes) ? L4("Copier pour GitHub", "Copy for GitHub", "Copiar para GitHub", "Copiar para o GitHub") : 0;

    DrawUiGlossyPad(pm, g_tab, w, h);

    if (pm.reqShare) {   // one SDL line for the tester's GitHub issue, so the next release knows this pad
        pm.reqShare = false;
        LoadMappingsFromFile(ModelConfigPath());
        ModelOwnWriteDone();
        const HidDeviceMapping* m = FindMapping(vid, pid);
        if (m && m->axisMapCount > 0) {
            std::vector<uint16_t> present = plat::PcPadAxisUsages(vid, pid);
            if (present.empty()) for (uint8_t i = 0; i < m->axisMapCount; i++) present.push_back(m->axisMap[i].usage);
            const std::string line = plat::SdlMappingLine(vid, pid, s_padName[g_padView], pm.btnIdx, m->axisMap, m->axisMapCount, present);
            ImGui::SetClipboardText(line.c_str());
            plat::Toast("%s", L4("Copi\xC3\xA9 : colle-le dans ton ticket GitHub", "Copied: paste it in your GitHub issue",
                                 "Copiado: p\xC3\xA9galo en tu ticket de GitHub", "Copiado: cole no seu ticket do GitHub"));
        }
    }

    if (pm.reqAxisButton) {
        pm.reqAxisButton = false;
        if (s_axStep >= 0) {   // skip
            s_axStep++; s_axRelease = false; s_axBase.clear();
            if (s_axStep >= 6) AxCaptureStop();
        } else {
            s_axStep = 0; s_axRelease = false; s_axN = 0; s_axBase.clear(); s_axTaken.clear();
            s_axVid = vid; s_axPid = pid;
        }
    }

    // Saved on the PC 1 s after the last change (one write per burst); Send takes it to the console.
    if (pm.reqSaveButtons) { pm.reqSaveButtons = false; s_saveButtonsAt = now; }
    if (pm.reqSaveStick)   { pm.reqSaveStick = false;   s_saveStickAt = now; }
    if (pm.reqGameNext) {   // next known game; what is pending is saved first
        pm.reqGameNext = false;
        if (s_saveButtonsAt > 0.0) { s_saveButtonsAt = -1.0; SavedToast(SavePadButtonsWin(pm, vid, pid)); ModelOwnWriteDone(); }
        const std::vector<uint32_t> games = ListKnownTitleIds(plat::WorkFile("known_titles.txt").c_str());
        int at = -1;
        for (int i = 0; i < (int)games.size(); i++) if (games[i] == pm.gameTitle) at = i;
        if (pm.gameTitle == 0) pm.gameTitle = games.empty() ? 0 : games[0];
        else pm.gameTitle = (at >= 0 && at + 1 < (int)games.size()) ? games[at + 1] : 0;
        static char s_gameLabel[24];
        _snprintf(s_gameLabel, sizeof(s_gameLabel) - 1, "%08X", (unsigned int)pm.gameTitle);
        s_gameLabel[sizeof(s_gameLabel) - 1] = '\0';
        pm.gameLabel = pm.gameTitle ? s_gameLabel : 0;
        s_keepGame = true;   // re-read that game's macros next frame
    }
    if (pm.reqPlayersMerged) {   // a console setting: changed in game (Scroll Lock) or in the console Studio
        pm.reqPlayersMerged = 0;
        plat::Toast("%s", L4("Joueurs : Scroll Lock en jeu, ou le Studio de la console.",
                             "Players: Scroll Lock in game, or the console Studio.",
                             "Jugadores: Bloq Despl en el juego, o el Studio de la consola.",
                             "Jogadores: Scroll Lock no jogo, ou o Studio do console."));
    }
    if (pm.reqFirstTimeSeen) {
        pm.reqFirstTimeSeen = false;
        plat::WriteWholeFile(plat::DataDir() + "pad_tutorial_seen.txt", "");
    }
    if (s_saveButtonsAt > 0.0 && now - s_saveButtonsAt > 1.0) {
        s_saveButtonsAt = -1.0;
        const bool ok = EnsurePadEntryWin(pm, vid, pid) && SavePadButtonsWin(pm, vid, pid);
        ModelOwnWriteDone();
        s_loadedGen = g_cfgGen;   // our own write: keep the wizard / editor state
        plat::Log("pad %04X:%04X buttons %s", vid, pid, ok ? "saved" : "NOT saved");
        SavedToast(ok);
    }
    if (s_saveStickAt > 0.0 && now - s_saveStickAt > 1.0) {
        s_saveStickAt = -1.0;
        const bool ok = EnsurePadEntryWin(pm, vid, pid) && ApplyPadStick(vid, pid, pm.invertRY, pm.deadzone, ModelConfigPath().c_str());
        ModelOwnWriteDone();
        s_loadedGen = g_cfgGen;   // our own write: keep the wizard / editor state
        plat::Log("pad %04X:%04X stick %s", vid, pid, ok ? "saved" : "NOT saved");
        SavedToast(ok);
    }
    if (pm.reqOpenPad >= 0) { g_padView = pm.reqOpenPad; pm.reqOpenPad = -1; }
    if (pm.reqRefresh) { pm.reqRefresh = false; consync::Pull(); }
    if (pm.reqBack >= 0) { pm.reqBack = -1; g_padView = -1; s_loadedFor = -2; }
}

// ============================================================================
// Page 1: keyboard & mouse
// ============================================================================
void DrawMappingPage(float w, float h) {
    static std::vector<UiDeviceEntry> s_kb, s_ms;
    static std::vector<UiGridEntry>   s_grid;
    static std::vector<std::string>   s_gridLabels, s_gridKeys;
    static std::vector<const char*>   s_targets;
    static UiMappingModel             s_model;

    const bool connected = consync::State() == consync::LINK_CONNECTED;

    // Same rule as the console Studio (2026-11-18, HB: an absent mouse stayed first and red):
    // the plugin's status says what is plugged into the console now; as soon as one keyboard
    // (mouse) is plugged there, the absent ones are hidden and the selection moves to a
    // plugged one. No fresh status (offline, old plugin) = every device, as before.
    // s_kbIdx / s_msIdx: position in the shown list -> index in g_keyboards / g_mice.
    static std::vector<int> s_kbIdx, s_msIdx;
    struct Lists {
        static void Build(const std::vector<Device>& all, char kind, bool connected,
                          std::vector<int>& idx, std::vector<UiDeviceEntry>& out, uint16_t& selVid, uint16_t& selPid,
                          std::string& lastActive) {
            const bool hide = consync::ConsoleHasPlugged(kind);
            idx.clear(); out.clear();
            // Two passes: plugged devices first (HB, 2026-12-09: an absent keyboard still came first).
            for (int pass = 0; pass < 2; pass++)
                for (size_t i = 0; i < all.size(); i++) {
                    const int plugged = consync::ConsolePlugged(kind, all[i].vid, all[i].pid);
                    const bool onPc = PcPresent(all[i].vid, all[i].pid) && PcAnswer(all[i].vid, all[i].pid, kind == 'k' ? 'K' : 'M') == 1;
                    if (hide && plugged != 1 && !onPc) continue;
                    UiDeviceEntry e;
                    e.name = all[i].name.c_str(); e.id = all[i].id.c_str();
                    e.active = plugged == 1 || onPc || (plugged < 0 && connected);
                    if (e.active != (pass == 0)) continue;
                    idx.push_back((int)i);
                    out.push_back(e);
                }
            // When what is plugged changes (start, plug, unplug), an absent selection moves to the
            // first plugged device. Only then: a device picked by hand afterwards stays picked.
            std::string active;
            bool selActive = false;
            for (size_t k = 0; k < idx.size(); k++) {
                if (!out[k].active) continue;
                active += all[idx[k]].id + ";";
                selActive = selActive || (all[idx[k]].vid == selVid && all[idx[k]].pid == selPid);
            }
            if (active != lastActive) {
                lastActive = active;
                if (!selActive && !active.empty()) { selVid = all[idx[0]].vid; selPid = all[idx[0]].pid; }
            }
            bool selShown = false;
            for (size_t k = 0; k < idx.size(); k++)
                selShown = selShown || (all[idx[k]].vid == selVid && all[idx[k]].pid == selPid);
            if (!selShown && !idx.empty()) { selVid = all[idx[0]].vid; selPid = all[idx[0]].pid; }
        }
        static int Pos(const std::vector<Device>& all, const std::vector<int>& idx, uint16_t vid, uint16_t pid) {
            for (size_t k = 0; k < idx.size(); k++)
                if (all[idx[k]].vid == vid && all[idx[k]].pid == pid) return (int)k;
            return 0;
        }
    };
    static std::string s_kbActive = "?", s_msActive = "?";   // "?": the first frame counts as a change
    Lists::Build(g_keyboards, 'k', connected, s_kbIdx, s_kb, g_kbVid, g_kbPid, s_kbActive);
    Lists::Build(g_mice, 'm', connected, s_msIdx, s_ms, g_msVid, g_msPid, s_msActive);
    const int kbIndex = Lists::Pos(g_keyboards, s_kbIdx, g_kbVid, g_kbPid);
    const int msIndex = Lists::Pos(g_mice, s_msIdx, g_msVid, g_msPid);
    BuildGrid(s_grid, s_gridLabels, s_gridKeys);

    s_model.langIndex = (GetLanguage() == LANG_EN) ? 1 : (GetLanguage() == LANG_PT_BR) ? 2 : (GetLanguage() == LANG_ES) ? 3 : 0;
    s_model.keyboards = s_kb.empty() ? nullptr : &s_kb[0];
    s_model.keyboardCount = (int)s_kb.size();
    s_model.mice = s_ms.empty() ? nullptr : &s_ms[0];
    s_model.mouseCount = (int)s_ms.size();
    CollectPadsWin();
    s_model.pads = s_padEntries;
    s_model.padCount = s_padCount;
    s_model.keyboardIndex = kbIndex < 0 ? 0 : kbIndex;
    s_model.mouseIndex = msIndex < 0 ? 0 : msIndex;
    s_model.detectedCount = (int)(s_kb.size() + s_ms.size());
    s_model.pluginAlive = connected;
    s_model.grid = s_grid.empty() ? nullptr : &s_grid[0];
    s_model.gridCount = (int)s_grid.size();

    s_model.sensitivity = &g_mouseSensitivity; s_model.sensitivityMin = 1000; s_model.sensitivityMax = 30000;
    s_model.deadzone = &g_mouseDeadzone;       s_model.deadzoneMin = 0;       s_model.deadzoneMax = 10000;
    s_model.antiDeadzone = &g_mouseAntiDeadzone; s_model.antiDeadzoneMin = 0; s_model.antiDeadzoneMax = 12000;
    s_model.antiDeadzoneY = &g_mouseAntiDeadzoneY;
    s_model.smoothing = &g_mouseSmoothing; s_model.smoothingMax = 100;
    s_model.invertY = &g_mouseInvertY;
    s_model.mouseDpiMeasured = (g_mouseCountsPerCm > 0.0f) ? (int)(g_mouseCountsPerCm * 2.54f + 0.5f) : 0;

    s_targets.clear();
    for (int i = 0; i < kMouseButtonTargetCount; i++) s_targets.push_back(Tr(kMouseButtonTargets[i].labelId));
    s_model.buttonTargets = &s_targets[0];
    s_model.buttonTargetCount = (int)s_targets.size();
    s_model.btnLeft = &g_btnLeft; s_model.btnRight = &g_btnRight; s_model.btnMiddle = &g_btnMiddle;
    s_model.wheelForward = &g_wheelFwd; s_model.wheelBackward = &g_wheelBack;
    s_model.sideFront = &g_sideFront; s_model.sideBack = &g_sideBack;
    s_model.buttonTargetBadge = kMouseButtonTargetBadge;
    s_model.appVersion = kWinAppVersion;
    s_model.hasSavedDefault = HasConfigDefault(plat::WorkFile("X360Remap_default.json").c_str());

    UpdateWizardModel(s_model);
    UpdateManualModel(s_model);

    DrawUiGlossyMapping(s_model, g_tab, w, h);

    // Mouse advanced settings: a gear at the end of the "Mouse settings" title (HB, 2026-12-09:
    // it belongs to the mouse part, not to the status bar).
    if (!s_model.wizardActive && s_model.manualCaptureIndex < 0) {
        const float k = w / 1280.0f, cx = 1220.0f * k, cy = 175.0f * k, r = 11.0f * k;
        ImGui::SetCursorPos(ImVec2(cx - 16.0f * k, cy - 16.0f * k));
        const bool open = ImGui::InvisibleButton("##mouse_advanced", ImVec2(32.0f * k, 32.0f * k));
        const bool hot = ImGui::IsItemHovered();
        const ImU32 col = hot ? IM_COL32(245, 211, 90, 255) : IM_COL32(111, 195, 255, 255);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (int t = 0; t < 8; t++) {   // teeth
            const float a = t * 3.14159265f / 4.0f;
            dl->AddLine(ImVec2(cx + cosf(a) * r * 0.8f, cy + sinf(a) * r * 0.8f), ImVec2(cx + cosf(a) * r * 1.3f, cy + sinf(a) * r * 1.3f), col, 3.5f * k);
        }
        dl->AddCircle(ImVec2(cx, cy), r * 0.85f, col, 24, 2.5f * k);
        dl->AddCircle(ImVec2(cx, cy), r * 0.35f, col, 16, 2.0f * k);
        if (hot) ImGui::SetTooltip("%s", L4("Souris : réglages avancés", "Mouse: advanced settings",
                                            "Ratón: ajustes avanzados", "Mouse: configurações avançadas"));
        if (open) UiWinOpenDialog("aim");
    }

    if (!g_kbValid)
        EmptyStatePanel(w, 38.0f, 254.0f, 348.0f, 372.0f,
                        L4("Aucun clavier vu par la console", "No keyboard seen by the console yet",
                           "Ningún teclado visto por la consola", "Nenhum teclado visto pelo console"),
                        HowToGetDevices());
    if (!g_msValid)
        EmptyStatePanel(w, 956.0f, 200.0f, 288.0f, 436.0f,
                        L4("Aucune souris vue par la console", "No mouse seen by the console yet",
                           "Ningún ratón visto por la consola", "Nenhum mouse visto pelo console"),
                        HowToGetDevices());

    // --- what the page asked for --------------------------------------------
    const Lang wanted = (s_model.langIndex == 1) ? LANG_EN : (s_model.langIndex == 2) ? LANG_PT_BR
                      : (s_model.langIndex == 3) ? LANG_ES : LANG_FR;
    if (wanted != GetLanguage()) {
        SetLanguage(wanted);
        plat::Settings().language = (int)wanted;
        plat::SaveSettings();
    }
    if (s_model.keyboardIndex >= 0 && s_model.keyboardIndex < (int)s_kbIdx.size()) {
        g_kbVid = g_keyboards[s_kbIdx[s_model.keyboardIndex]].vid;
        g_kbPid = g_keyboards[s_kbIdx[s_model.keyboardIndex]].pid;
    }
    if (s_model.mouseIndex >= 0 && s_model.mouseIndex < (int)s_msIdx.size()) {
        g_msVid = g_mice[s_msIdx[s_model.mouseIndex]].vid;
        g_msPid = g_mice[s_msIdx[s_model.mouseIndex]].pid;
    }

    if (s_model.requestOpenPad >= 0) {
        if (s_model.requestOpenPad < s_padCount) g_padView = s_model.requestOpenPad;
        s_model.requestOpenPad = -1;
    }
    if (s_model.requestRefreshDevices) {
        s_model.requestRefreshDevices = false;
        consync::Pull();   // the list comes from the console
    }
    if (s_model.requestStartWizard) {
        s_model.requestStartWizard = false;
        if (!g_kbValid) NoDeviceToast();
        else {
            const std::vector<AssistantStep> steps = DefaultKeyboardWizardSteps();
            g_wizard = new WizardSession(g_kbVid, g_kbPid, steps, HoldTicks());
            g_wizardJustStarted = true;
            plat::Log("keyboard wizard started (%04X:%04X, %d steps)", g_kbVid, g_kbPid, (int)steps.size());
        }
    }
    s_model.requestToggleManualMode = false;
    if (s_model.requestManualAssignIndex >= 0) {
        const int idx = s_model.requestManualAssignIndex;
        s_model.requestManualAssignIndex = -1;
        const std::vector<AssistantStep> all = DefaultKeyboardWizardSteps();
        if (!g_kbValid) NoDeviceToast();
        else if (!g_manual && !g_wizard && idx < (int)all.size()) {
            std::vector<AssistantStep> one;
            one.push_back(all[idx]);
            g_manual = new WizardSession(g_kbVid, g_kbPid, one, HoldTicks());
            g_manualIndex = idx;
            g_manualJustStarted = true;
        }
    }
    if (s_model.requestWizardClose) {
        s_model.requestWizardClose = false;
        delete g_wizard;
        g_wizard = nullptr;
        g_wizardSaveAttempted = false;
        g_wizardSaveOk = false;
    }
    if (s_model.requestSaveMouse) {
        s_model.requestSaveMouse = false;
        if (!g_msValid) NoDeviceToast();
        else {
            const bool ok = ApplyMouseSettingsFull(g_msVid, g_msPid, g_mouseSensitivity, g_mouseInvertY, g_mouseDeadzone,
                                                   g_mouseAntiDeadzone, ModelConfigPath().c_str(),
                                                   g_mouseAntiDeadzoneY, g_mouseSmoothing);
            ModelOwnWriteDone();
            const bool okBtn = SaveMouseButtonBindings();
            plat::Log(ok ? "mouse settings saved (sensitivity=%d deadzone=%d antiDeadzone=%d)" : "FAILED to save mouse settings",
                      g_mouseSensitivity, g_mouseDeadzone, g_mouseAntiDeadzone);
            SavedToast(ok && okBtn);
        }
    }
    if (s_model.requestSaveButtons) {
        s_model.requestSaveButtons = false;
        if (!g_msValid) NoDeviceToast();
        else SavedToast(SaveMouseButtonBindings());
    }
    if (s_model.requestSaveDefault) {
        s_model.requestSaveDefault = false;
        const bool ok = SaveConfigAsDefault(ModelConfigPath().c_str(), plat::WorkFile("X360Remap_default.json").c_str());
        plat::Toast("%s", ok ? L4("Réglages actuels enregistrés comme défaut", "Current settings saved as default",
                                  "Ajustes actuales guardados por defecto", "Configurações atuais salvas como padrão")
                             : L4("ÉCHEC de l'enregistrement", "Saving FAILED", "ERROR al guardar", "FALHA ao salvar"));
    }
    if (s_model.requestRestoreDefault) {
        s_model.requestRestoreDefault = false;
        const std::string def = plat::WorkFile("X360Remap_default.json");
        const bool hadDefault = HasConfigDefault(def.c_str());
        const bool ok = hadDefault ? RestoreConfigDefault(ModelConfigPath().c_str(), def.c_str())
                                   : RestoreFactoryConfig(ModelConfigPath().c_str());
        ModelWorkingCopyChanged();
        plat::Toast("%s", ok ? (hadDefault ? L4("Réglages par défaut restaurés", "Default settings restored",
                                                "Ajustes por defecto restaurados", "Configurações padrão restauradas")
                                           : L4("Réglages d'origine restaurés", "Factory settings restored",
                                                "Ajustes de fábrica restaurados", "Configurações de fábrica restauradas"))
                             : L4("ÉCHEC de la restauration", "Restore FAILED", "ERROR al restaurar", "FALHA ao restaurar"));
    }
    if (s_model.requestMeasureMouse || s_model.requestStartCalibration) {
        s_model.requestMeasureMouse = false;
        s_model.requestStartCalibration = false;
        // Both need the raw reports of the mouse plugged into the console.
        plat::Toast("%s", L4("Mesure et calibration : à faire dans le Studio de la console",
                             "Measuring and calibrating: done in the console Studio",
                             "Medición y calibración: se hacen en el Studio de la consola",
                             "Medição e calibração: feitas no Studio do console"));
    }
    s_model.requestFallback = -1;
    s_model.requestAdvanced = false;
}

// ============================================================================
// Page 2: game profiles
// ============================================================================
struct GameEntry {
    uint32_t    tid;
    std::string name, auroraName, cameraName, xeniaName;
    bool        console = false;   // in the Aurora library or seen by the plugin
    void*       tex;
    int         w, h;
    int         coverState;   // 0 not tried, 1 asked to the console, 2 done (loaded or absent)
};
std::vector<GameEntry> g_games;
std::vector<MouseProfileInfo> g_profiles;
bool     g_gamesDirty = true;
void*    g_bigCover = nullptr;
int      g_bigW = 0, g_bigH = 0;
uint32_t g_bigTid = 0;
uint32_t g_selectedTid = 0;
bool     g_gamesOpenDemo = false;   // --open=games-open (screenshots)
bool     g_gamesFoldersDemo = false;   // --open=games-folders (screenshots)
bool     g_gamesCoversDemo = false;    // --open=games-covers: the XboxUnity picker for the game in front

int   g_profSensitivity = 10000, g_profDeadzone = 0, g_profAntiDeadzone = 0, g_profStickLayout = 0;
int   g_profAntiDeadzoneY = 0, g_profSmoothing = 0, g_profCurveType = 0;
bool  g_profInvertY = false;
float g_profCurveExp = 1.5f;
int   g_profGimxMode = 0, g_profGimxBuffer = 2;   // GIMX method of the edited game (1.4.2)
float g_profGimxDz = 20.0f, g_profGimxMultX = 4.0f, g_profGimxMultY = 4.0f, g_profGimxExp = 0.85f, g_profGimxFilter = 0.5f;

const char* ProfileName(uint32_t tid) {
    for (size_t i = 0; i < g_profiles.size(); i++)
        if (g_profiles[i].titleId == tid) return g_profiles[i].gameName;
    return "";
}
bool HasProfile(uint32_t tid) {
    for (size_t i = 0; i < g_profiles.size(); i++)
        if (g_profiles[i].titleId == tid) return true;
    return false;
}

void LoadProfileIntoEditor(const MouseProfileInfo& p) {
    g_profSensitivity = (p.mouseSensitivity != 0) ? p.mouseSensitivity : g_mouseSensitivity;
    g_profInvertY = (p.invertMouseY != -1) ? (p.invertMouseY != 0) : g_mouseInvertY;
    g_profDeadzone = (p.deadzone != -1) ? p.deadzone : g_mouseDeadzone;
    g_profAntiDeadzone = (p.antiDeadzone >= 0) ? p.antiDeadzone : g_mouseAntiDeadzone;
    g_profStickLayout = (p.stickLayout > 0 && p.stickLayout < STICKS_LAYOUT_COUNT) ? p.stickLayout : 0;
    g_profAntiDeadzoneY = (p.antiDeadzoneY >= 0) ? p.antiDeadzoneY : g_mouseAntiDeadzoneY;
    g_profSmoothing = (p.smoothingMs >= 0) ? p.smoothingMs : g_mouseSmoothing;
    if (p.curveType == CURVE_EXPONENTIAL) { g_profCurveType = 1; g_profCurveExp = p.curveExponent; }
    else g_profCurveType = 0;
    GimxEditorValues(&p, &g_profGimxMode, &g_profGimxDz, &g_profGimxMultX, &g_profGimxMultY,
                     &g_profGimxExp, &g_profGimxFilter, &g_profGimxBuffer);
}

void ResetProfileEditor() {
    g_profSensitivity = g_mouseSensitivity; g_profInvertY = g_mouseInvertY; g_profDeadzone = g_mouseDeadzone;
    g_profAntiDeadzone = g_mouseAntiDeadzone; g_profStickLayout = 0; g_profAntiDeadzoneY = g_mouseAntiDeadzoneY;
    g_profSmoothing = g_mouseSmoothing; g_profCurveType = 0; g_profCurveExp = 1.5f;
    GimxEditorValues(nullptr, &g_profGimxMode, &g_profGimxDz, &g_profGimxMultX, &g_profGimxMultY,
                     &g_profGimxExp, &g_profGimxFilter, &g_profGimxBuffer);
}

void LoadEditorForSelection() {
    for (size_t k = 0; k < g_profiles.size(); k++)
        if (g_profiles[k].titleId == g_selectedTid) { LoadProfileIntoEditor(g_profiles[k]); return; }
    ResetProfileEditor();
}

// Aim changes from the Xenia loop (2026-12-13; the F5/F6/F7 keys are off since 2026-12-17): into the game profile, so Send takes them to
// the console. The other fields keep what the profile (or the device) has; the editor then
// shows the selected game again.
void SaveAimToProfile(uint32_t tid, int32_t sens, bool invert) {
    if (!g_msValid || !tid) { plat::Log("aim %08X: no mouse chosen, sensitivity %d not saved", (unsigned)tid, (int)sens); return; }
    const uint32_t keep = g_selectedTid;
    g_selectedTid = tid;
    LoadEditorForSelection();
    g_profSensitivity = sens;
    g_profInvertY = invert;
    const char* name = ProfileName(tid);
    for (size_t i = 0; !name[0] && i < g_games.size(); i++)
        if (g_games[i].tid == tid) name = g_games[i].name.c_str();
    char nm[32];
    _snprintf(nm, sizeof(nm) - 1, "%s", name); nm[sizeof(nm) - 1] = 0;
    const bool ok = ApplyMouseProfileFull(g_msVid, g_msPid, tid, g_profSensitivity, g_profInvertY, g_profDeadzone,
                                          g_profCurveType == 1 ? CURVE_EXPONENTIAL : CURVE_LINEAR, g_profCurveExp,
                                          nm[0] ? nm : nullptr, g_profAntiDeadzone, ModelConfigPath().c_str(),
                                          g_profStickLayout, g_profAntiDeadzoneY, g_profSmoothing);
    ModelOwnWriteDone();
    plat::Log(ok ? "aim %08X: sensitivity %d, invert %d saved in the game profile" : "aim %08X: FAILED to save sensitivity %d",
              (unsigned)tid, (int)sens, invert ? 1 : 0);
    if (ok) g_gamesDirty = true;   // reloads g_profiles
    g_selectedTid = keep;
    if (keep != tid) LoadEditorForSelection();
}

void FreeCovers() {
    for (size_t i = 0; i < g_games.size(); i++) ModelReleaseTexture(g_games[i].tex);
    ModelReleaseTexture(g_bigCover);
    g_bigCover = nullptr;
    g_bigTid = 0;
}

void AddGame(uint32_t tid, const char* auroraName, const char* cameraName) {
    if (tid == 0) return;
    for (size_t i = 0; i < g_games.size(); i++) {
        if (g_games[i].tid != tid) continue;
        if (auroraName && auroraName[0] && g_games[i].auroraName.empty()) g_games[i].auroraName = auroraName;
        if (cameraName && cameraName[0] && g_games[i].cameraName.empty()) g_games[i].cameraName = cameraName;
        return;
    }
    GameEntry e;
    e.tid = tid; e.tex = nullptr; e.w = e.h = 0; e.coverState = 0;
    if (auroraName) e.auroraName = auroraName;
    if (cameraName) e.cameraName = cameraName;
    g_games.push_back(e);
}

bool GameNameLess(const GameEntry& a, const GameEntry& b) { return _stricmp(a.name.c_str(), b.name.c_str()) < 0; }

// Games of Aurora (exact names) + games seen by the plugin + games that have a
// profile + games that have a learned camera line.
void BuildGameLibrary() {
    FreeCovers();
    g_games.clear();
    g_profiles = g_msValid ? ListMouseProfiles(g_msVid, g_msPid, ModelConfigPath().c_str()) : std::vector<MouseProfileInfo>();
    ModelOwnWriteDone();   // ListMouseProfiles reloaded the same file

    std::string db;
    if (plat::ReadWholeFile(plat::CacheFile("content.db"), db) && !db.empty()) {
        std::vector<AuroraTitle> titles;
        ReadAuroraTitles((const unsigned char*)db.data(), db.size(), titles);
        // Only the games stored on the console (HB 2026-12-12): Aurora also lists the PC's games
        // that NetISO Manager serves (\NetISO\...) while it is open, and tools (DashLaunch, this Studio).
        for (size_t i = 0; i < titles.size(); i++) {
            const AuroraTitle& t = titles[i];
            if (t.dir.compare(0, 8, "\\NetISO\\") == 0 || (t.titleId >> 16) >= 0xFFFE || t.dir == "\\X360RemapStudio") continue;
            AddGame(t.titleId, t.name.c_str(), nullptr);
            for (size_t k = 0; k < g_games.size(); k++) if (g_games[k].tid == t.titleId) g_games[k].console = true;
        }
    }
    const std::vector<uint32_t> seen = ListKnownTitleIds(plat::WorkFile("known_titles.txt").c_str());
    for (size_t i = 0; i < seen.size(); i++) {
        // System Title IDs (dashboards, Aurora, tools) are not games.
        if ((seen[i] >> 16) >= 0xFFFE && !HasProfile(seen[i])) continue;
        AddGame(seen[i], nullptr, nullptr);   // played on the console, maybe through NetISO: not counted as stored there
    }
    // This PC's Xenia games (recent, added, game folders) get a profile too.
    const std::vector<AimGameInfo>& pc = AimPageGames();
    for (size_t i = 0; i < pc.size(); i++) {
        if (!pc[i].titleId) continue;
        AddGame(pc[i].titleId, nullptr, nullptr);
        for (size_t k = 0; k < g_games.size(); k++)
            if (g_games[k].tid == pc[i].titleId && g_games[k].xeniaName.empty()) g_games[k].xeniaName = pc[i].name;
    }
    for (size_t i = 0; i < g_profiles.size(); i++) AddGame(g_profiles[i].titleId, nullptr, nullptr);

    std::string cams, xcams;
    plat::ReadWholeFile(plat::WorkFile("camera_addresses.txt"), cams);
    if (plat::ReadWholeFile(plat::WorkFile("xenia_camera_lines.txt"), xcams)) cams += "\n" + xcams;
    size_t start = 0;
    while (start < cams.size()) {
        size_t end = cams.find('\n', start);
        if (end == std::string::npos) end = cams.size();
        const std::string line = cams.substr(start, end - start);
        start = end + 1;
        LearnedCamera cam;
        if (CamParseLine(line.c_str(), &cam)) AddGame(cam.titleId, nullptr, cam.name);
    }
    // Built-in cameras only give a readable name to games already listed.
    for (size_t i = 0; i < kCamKnownCount; i++) {
        LearnedCamera cam;
        if (!CamParseLine(kCamKnownLines[i], &cam)) continue;
        for (size_t k = 0; k < g_games.size(); k++)
            if (g_games[k].tid == cam.titleId && g_games[k].cameraName.empty()) g_games[k].cameraName = cam.name;
    }
    for (size_t i = 0; i < g_games.size(); i++) {
        GameEntry& e = g_games[i];
        const char* pn = ProfileName(e.tid);
        const bool prefix = pn[0] && !e.auroraName.empty() && e.auroraName.compare(0, strlen(pn), pn) == 0;
        if (pn[0] && !prefix) e.name = pn;
        else if (!e.auroraName.empty()) e.name = e.auroraName;
        else if (pn[0]) e.name = pn;
        else if (!e.cameraName.empty()) e.name = e.cameraName;
        else if (!e.xeniaName.empty()) e.name = e.xeniaName;
        else {
            char buf[32];
            _snprintf(buf, sizeof(buf) - 1, "Title ID %08X", (unsigned)e.tid); buf[sizeof(buf) - 1] = 0;
            e.name = buf;
        }
    }
    std::sort(g_games.begin(), g_games.end(), GameNameLess);
}

// A PNG / JPEG / BMP cover (chosen, or downloaded from XboxUnity) at most maxW x maxH, box-averaged.
void* LoadCoverBytes(const std::string& bytes, int maxW, int maxH, int& w, int& h) {
    if (bytes.empty()) return nullptr;
    int fw = 0, sh = 0, comp = 0;
    unsigned char* px = stbi_load_from_memory((const unsigned char*)bytes.data(), (int)bytes.size(), &fw, &sh, &comp, 4);
    if (!px) return nullptr;
    // A whole box (back, spine and front side by side, wider than tall) keeps its front, the right part (NetISO's front_cover).
    // shortcut: assumes the usual 440x600 front; a user crops by hand otherwise.
    const int sw = fw > sh ? std::min(fw, (int)std::lround(sh * 440.0 / 600.0)) : fw, sx = fw - sw;
    const float k = std::min(1.0f, std::min((float)maxW / sw, (float)maxH / sh));
    w = std::max(1, (int)(sw * k)); h = std::max(1, (int)(sh * k));
    std::vector<unsigned char> out((size_t)w * h * 4);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const int x0 = x * sw / w, x1 = std::max(x0 + 1, (x + 1) * sw / w), y0 = y * sh / h, y1 = std::max(y0 + 1, (y + 1) * sh / h);
            unsigned sum[4] = { 0, 0, 0, 0 };
            for (int yy = y0; yy < y1; yy++)
                for (int xx = x0; xx < x1; xx++)
                    for (int c = 0; c < 4; c++) sum[c] += px[((size_t)yy * fw + sx + xx) * 4 + c];
            const unsigned n = (unsigned)((x1 - x0) * (y1 - y0));
            for (int c = 0; c < 4; c++) out[((size_t)y * w + x) * 4 + c] = (unsigned char)(sum[c] / n);
        }
    stbi_image_free(px);
    return ModelCreateTexture(&out[0], w, h);
}

void* LoadCoverPicture(const std::string& path, int maxW, int maxH, int& w, int& h) {
    std::string bytes;
    return plat::ReadWholeFile(path, bytes) ? LoadCoverBytes(bytes, maxW, maxH, w, h) : nullptr;
}

void* LoadCoverFromCache(uint32_t tid, int maxW, int maxH, int& w, int& h) {
    char name[40];
    _snprintf(name, sizeof(name) - 1, "covers\\%08X.asset", (unsigned)tid); name[sizeof(name) - 1] = 0;
    std::string picture;   // one the user chose or XboxUnity's wins over the console's
    if (CoverPicturePath(tid, &picture)) {
        void* tex = LoadCoverPicture(picture, maxW, maxH, w, h);
        if (tex) return tex;
    }
    std::string bytes;
    if (!plat::ReadWholeFile(plat::CacheFile(name), bytes) || bytes.empty()) return nullptr;   // Aurora's own, from the console
    std::vector<unsigned char> rgba;
    if (!DecodeAuroraAsset((const unsigned char*)bytes.data(), bytes.size(), AURORA_ASSET_BOXART, maxW, maxH, rgba, w, h, true))
        return nullptr;
    return ModelCreateTexture(&rgba[0], w, h);
}

bool CoverCached(uint32_t tid) {
    char name[40];
    _snprintf(name, sizeof(name) - 1, "covers\\%08X.asset", (unsigned)tid); name[sizeof(name) - 1] = 0;
    std::string picture;
    return plat::FileExists(plat::CacheFile(name)) || CoverPicturePath(tid, &picture);
}

void DrawGamesPage(float w, float h) {
    static GlossyGamesModel gm;
    static std::vector<GlossyGame> s_view;
    static uint64_t s_titlesStamp = ~0ull, s_camStamp = ~0ull;
    static uint32_t s_extGen = 0, s_auroraGen = ~0u;
    static uint16_t s_vid = 0, s_pid = 0;
    static char s_nameBuf[32] = "";
    static bool s_nameOpen = false;

    const uint64_t titlesStamp = plat::FileStamp(plat::WorkFile("known_titles.txt"));
    const uint64_t camStamp = CameraFilesStamp();
    const uint32_t auroraGen = consync::AuroraGeneration();
    const bool auroraChanged = (s_auroraGen != auroraGen);
    static uint64_t s_dbSeen = 0;
    const uint64_t dbNow = plat::FileStamp(plat::CacheFile("content.db"));   // a refresh rewrites it
    const std::vector<AimGameInfo>& pc = AimPageGames();
    static size_t s_pcCount = ~(size_t)0;
    if (pc.size() != s_pcCount) { s_pcCount = pc.size(); g_gamesDirty = true; }
    if (g_gamesDirty || titlesStamp != s_titlesStamp || camStamp != s_camStamp || s_extGen != g_externalGen ||
        s_vid != g_msVid || s_pid != g_msPid || dbNow != s_dbSeen) {
        g_gamesDirty = false;
        s_titlesStamp = titlesStamp; s_camStamp = camStamp; s_extGen = g_externalGen;
        s_vid = g_msVid; s_pid = g_msPid; s_dbSeen = dbNow;
        BuildGameLibrary();
        LoadEditorForSelection();
    }
    if (auroraChanged) {
        // A cover arrived: games still waiting look in the cache again.
        s_auroraGen = auroraGen;
        for (size_t i = 0; i < g_games.size(); i++)
            if (g_games[i].coverState == 1) g_games[i].coverState = 0;
        if (!g_bigCover) g_bigTid = 0;
    }
    for (uint32_t tid; CoverTakeChanged(&tid);) {   // a cover downloaded or chosen: drawn again from the cache
        for (size_t i = 0; i < g_games.size(); i++)
            if (g_games[i].tid == tid) { ModelReleaseTexture(g_games[i].tex); g_games[i].tex = nullptr; g_games[i].coverState = 0; }
        if (g_bigTid == tid) g_bigTid = 0;
    }

    s_view.resize(g_games.size());
    int selected = -1;
    for (size_t i = 0; i < g_games.size(); i++) {
        GlossyGame& v = s_view[i];
        v.titleId = g_games[i].tid;
        v.name = g_games[i].name.c_str();
        v.cover = (ImTextureID)g_games[i].tex;
        v.coverW = g_games[i].w; v.coverH = g_games[i].h;
        v.hasProfile = HasProfile(v.titleId);
        if (v.titleId == g_selectedTid) selected = (int)i;
    }
    gm.games = s_view.empty() ? nullptr : &s_view[0];
    gm.gameCount = (int)s_view.size();
    gm.selected = selected;
    gm.auroraFound = consync::AuroraFound() || dbNow;
    const ModelDevice mouse = ModelSelectedMouse();
    gm.mouseName = mouse.valid ? mouse.name : nullptr;
    gm.sensitivity = &g_profSensitivity; gm.deadzone = &g_profDeadzone; gm.antiDeadzone = &g_profAntiDeadzone;
    gm.stickLayout = &g_profStickLayout; gm.antiDeadzoneY = &g_profAntiDeadzoneY; gm.smoothing = &g_profSmoothing;
    gm.invertY = &g_profInvertY; gm.curveType = &g_profCurveType; gm.curveExp = &g_profCurveExp;
    gm.gimxMode = &g_profGimxMode; gm.gimxDz = &g_profGimxDz; gm.gimxMultX = &g_profGimxMultX; gm.gimxMultY = &g_profGimxMultY;
    gm.gimxExp = &g_profGimxExp; gm.gimxFilter = &g_profGimxFilter; gm.gimxBuffer = &g_profGimxBuffer;
    gm.bigCover = (selected >= 0 && g_bigTid == g_selectedTid) ? (ImTextureID)g_bigCover : 0;
    gm.bigW = g_bigW; gm.bigH = g_bigH;
    gm.nameEditing = false;
    gm.nameBuf = s_nameBuf;

    // --- Games page: carousel tiles (library games, then PC games without a Title ID) ----
    static GamesPageState s_st;
    if (g_gamesFoldersDemo) { g_gamesFoldersDemo = false; s_st.folders = true; }
    if (s_st.filter < 0) {   // first visit: the games of where the user plays (welcome page choice)
        const int dest = plat::Settings().destination;
        s_st.filter = dest == 1 ? 1 : dest == 2 ? 2 : 0;
    }
    static std::vector<GamesTile> s_tiles;
    s_tiles.clear();
    s_st.counts[0] = s_st.counts[1] = s_st.counts[2] = 0;
    for (size_t i = 0; i < g_games.size(); i++) {
        GamesTile t;
        t.tid = g_games[i].tid; t.name = g_games[i].name; t.libIndex = (int)i;
        t.tex = (g_bigTid == t.tid && g_bigCover) ? g_bigCover : g_games[i].tex;
        t.onConsole = g_games[i].console; t.hasProfile = s_view[i].hasProfile;
        for (size_t k = 0; k < pc.size(); k++)
            if (pc[k].titleId == t.tid) { t.pcPath = pc[k].path; t.camStatus = pc[k].status; break; }
        if (t.pcPath.empty()) t.camStatus = !g_games[i].cameraName.empty() ? 2 : 0;
        // HB 2026-12-12: the games of this PC and every game of the console's Aurora library
        // (console-only ones dark with a ribbon: they cannot start here), plus any game with a profile.
        if (t.pcPath.empty() && !t.onConsole && !t.hasProfile) continue;
        s_st.counts[0]++; if (t.onConsole) s_st.counts[1]++; if (!t.pcPath.empty()) s_st.counts[2]++;
        if ((s_st.filter == 1 && !t.onConsole) || (s_st.filter == 2 && t.pcPath.empty())) continue;
        s_tiles.push_back(t);
    }
    for (size_t k = 0; k < pc.size(); k++) {   // PC games whose Title ID is unreadable
            if (pc[k].titleId) continue;
            s_st.counts[0]++; s_st.counts[2]++;
            if (s_st.filter == 1) continue;
            GamesTile t;
            t.name = pc[k].name; t.pcPath = pc[k].path; t.camStatus = pc[k].status;
            s_tiles.push_back(t);
        }
    // The game in front stays in front when the list is rebuilt (cover arrived, profile saved).
    static uint32_t s_shownTid = 0;
    static std::string s_shownPath;
    {
        const int f = s_st.focus;
        const bool same = f >= 0 && f < (int)s_tiles.size() && s_tiles[f].tid == s_shownTid && (s_shownTid || s_tiles[f].pcPath == s_shownPath);
        if (!same && (s_shownTid || !s_shownPath.empty()))
            for (size_t i = 0; i < s_tiles.size(); i++)
                if (s_shownTid ? s_tiles[i].tid == s_shownTid : s_tiles[i].pcPath == s_shownPath) { s_st.focus = (int)i; s_st.pos = (float)i; break; }
    }
    const int libSel = (s_st.focus >= 0 && s_st.focus < (int)s_tiles.size()) ? s_tiles[s_st.focus].libIndex : -1;
    gm.panelOnly = true;
    gm.selected = -1;
    DrawUiGlossyGames(gm, g_tab, w, h);   // header and background (the panel is drawn on request below)

    GamesProfileView pv;
    pv.ownProfile = libSel >= 0 && HasProfile(g_games[libSel].tid);
    pv.sensitivity = &g_profSensitivity;
    pv.gimxMode = &g_profGimxMode; pv.gimxMultX = &g_profGimxMultX; pv.gimxMultY = &g_profGimxMultY;
    // "Import from XboxUnity...": the site's pictures become textures as they arrive, one per frame.
    if (s_st.coverPicker) {
        const CoverChoicesState cs = CoverChoicesNow();
        if (cs.titleId == s_st.coverTid) {
            s_st.choicesDone = cs.done;
            std::string bytes;
            if (s_st.choices.size() < cs.count && CoverChoicePicture(s_st.choices.size(), &bytes)) {
                GamesPageState::Choice c;
                c.tex = LoadCoverBytes(bytes, 128, 176, c.w, c.h);
                s_st.choices.push_back(c);
            }
        }
    }
    const int req = DrawGamesCarousel(s_tiles, s_st, pv, w);
    if (g_gamesCoversDemo && s_st.focus >= 0 && s_st.focus < (int)s_tiles.size()) {
        g_gamesCoversDemo = false;
        s_st.coverTid = s_tiles[s_st.focus].tid;
        s_st.coverPicker = true; s_st.choices.clear(); s_st.choicesDone = false; CoverChoicesStart(s_st.coverTid);
    }
    if (req == GR_COVER_UNITY) { s_st.coverPicker = true; s_st.choices.clear(); s_st.choicesDone = false; CoverChoicesStart(s_st.coverTid); }
    if (req == GR_COVER_PICK) { CoverFromChoice(s_st.coverTid, (size_t)s_st.coverPick); s_st.coverPicker = false; }
    if (req == GR_COVER_RESET) CoverDownloadAgain(s_st.coverTid);
    if (req == GR_COVER_FILE) {
        std::string picture;
        if (plat::OpenFileDialog(ImGui::GetIO().ImeWindowHandle, L"Image (PNG, JPG, BMP)\0*.png;*.jpg;*.jpeg;*.bmp\0\0", picture)) CoverFromFile(s_st.coverTid, picture);
    }
    if (!s_st.coverPicker && !s_st.choices.empty()) {   // picker closed: its pictures go
        for (size_t i = 0; i < s_st.choices.size(); i++) ModelReleaseTexture(s_st.choices[i].tex);
        s_st.choices.clear();
    }
    if (g_gamesOpenDemo && g_selectedTid)   // --open=games-open --game=<tid>: that game's page
        for (size_t i = 0; i < s_tiles.size(); i++) if (s_tiles[i].tid == g_selectedTid) { s_st.focus = (int)i; break; }
    // Remember the game in front only now: the carousel may have moved it this frame.
    s_shownTid = 0; s_shownPath.clear();
    if (s_st.focus >= 0 && s_st.focus < (int)s_tiles.size()) { s_shownTid = s_tiles[s_st.focus].tid; s_shownPath = s_tiles[s_st.focus].pcPath; }

    // The game in front is the selected game (its profile loads in the editor).
    const int newSel = (s_st.focus >= 0 && s_st.focus < (int)s_tiles.size()) ? s_tiles[s_st.focus].libIndex : -1;
    const uint32_t newTid = newSel >= 0 ? g_games[newSel].tid : 0;
    const bool switched = newTid != g_selectedTid;
    if (switched) { g_selectedTid = newTid; LoadEditorForSelection(); }
    if (req == GR_MORE_SETTINGS) s_st.settings = true;
    if (req == GR_REFRESH) { AimPageRescan(); consync::RefreshAurora(); g_gamesDirty = true; }
    if (switched) s_st.settings = false;
    if (g_gamesOpenDemo && newSel >= 0) { g_gamesOpenDemo = false; s_st.settings = true; }   // --open=games-open

    // The game's page: the shared profile panel (sliders, mouse method, save) on its right,
    // over the glass the carousel drew. Closed by its cross or Esc (games_page_win).
    if (s_st.settings && newSel >= 0 && !s_st.coverPicker) {
        gm.noHeader = gm.noCover = true;
        gm.selected = newSel;
        DrawUiGlossyGames(gm, g_tab, w, h);
        gm.noHeader = gm.noCover = false;
    }
    gm.selected = newSel;   // rename / save / delete below act on it
    if (req == GR_SAVE_PROFILE && newSel >= 0) gm.reqSave = true;   // the sensitivity slider was let go
    gm.firstVisible = (int)g_games.size(); gm.lastVisible = -1;
    for (int i = s_st.firstShown; i <= s_st.lastShown && i < (int)s_tiles.size(); i++) {
        const int li = s_tiles[i].libIndex;
        if (li < 0) continue;
        gm.firstVisible = std::min(gm.firstVisible, li); gm.lastVisible = std::max(gm.lastVisible, li);
    }

    // --- covers: one per frame at most, visible cells first ---------------------
    bool didOne = false;
    for (int i = gm.firstVisible; i <= gm.lastVisible && i < (int)g_games.size() && !didOne; i++) {
        if (i < 0) continue;
        GameEntry& e = g_games[i];
        if (e.coverState != 0) continue;
        if (CoverCached(e.tid)) {
            e.tex = LoadCoverFromCache(e.tid, 128, 176, e.w, e.h);
            e.coverState = 2;
            didOne = true;
        } else {
            consync::RequestCover(e.tid);   // Aurora's, when the console is there
            CoverDownload(e.tid);           // else XboxUnity's, as NetISO Manager does
            e.coverState = 1;
        }
    }
    if (gm.selected >= 0 && g_bigTid != g_selectedTid && !didOne) {
        ModelReleaseTexture(g_bigCover);
        g_bigCover = LoadCoverFromCache(g_selectedTid, 300, 410, g_bigW, g_bigH);
        g_bigTid = g_selectedTid;
    }

    // --- rename: a real text field on the PC -------------------------------------
    if (gm.reqEditName && gm.selected >= 0) {
        _snprintf(s_nameBuf, sizeof(s_nameBuf) - 1, "%s", g_games[gm.selected].name.c_str());
        s_nameBuf[sizeof(s_nameBuf) - 1] = 0;
        s_nameOpen = true;
        ImGui::OpenPopup("##rename_game");
    }
    bool renamed = false;
    if (s_nameOpen) {
        ImGui::SetNextWindowPos(ImVec2(w * 0.5f, h * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal("##rename_game", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
            ImGui::TextUnformatted(L4("Nom du jeu", "Game name", "Nombre del juego", "Nome do jogo"));
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(420.0f * (w / 1280.0f));
            const bool enter = ImGui::InputText("##name", s_nameBuf, sizeof(s_nameBuf), ImGuiInputTextFlags_EnterReturnsTrue);
            if (ImGui::Button("OK") || enter) { renamed = s_nameBuf[0] != 0; s_nameOpen = false; ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button(L4("Annuler", "Cancel", "Cancelar", "Cancelar")) || ImGui::IsKeyPressed(ImGui::GetKeyIndex(ImGuiKey_Escape))) {
                s_nameOpen = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        } else {
            s_nameOpen = false;
        }
    }

    // --- actions --------------------------------------------------------------------
    if ((gm.reqSave || renamed) && gm.selected >= 0) {
        if (!g_msValid) NoDeviceToast();
        else {
            const GameEntry& e = g_games[gm.selected];
            char name[32];
            _snprintf(name, sizeof(name) - 1, "%s", renamed ? s_nameBuf : e.name.c_str()); name[sizeof(name) - 1] = 0;
            const uint8_t curveType = (g_profCurveType == 1) ? CURVE_EXPONENTIAL : CURVE_LINEAR;
            bool ok = ApplyMouseProfileFull(g_msVid, g_msPid, e.tid, g_profSensitivity, g_profInvertY, g_profDeadzone,
                                            curveType, g_profCurveExp, name, g_profAntiDeadzone,
                                            ModelConfigPath().c_str(), g_profStickLayout, g_profAntiDeadzoneY, g_profSmoothing);
            if (ok && g_profGimxMode != GIMX_MODE_INHERIT)
                ok = ApplyMouseProfileGimx(g_msVid, g_msPid, e.tid, g_profGimxMode, g_profGimxDz, g_profGimxMultX,
                                           g_profGimxMultY, g_profGimxExp, g_profGimxFilter, g_profGimxBuffer,
                                           ModelConfigPath().c_str());
            ModelOwnWriteDone();
            plat::Log(ok ? "profile %08X saved (%s)" : "FAILED to save profile %08X (%s)", (unsigned)e.tid, name);
            if (!ok || gm.reqSaveExplicit || renamed) SavedToast(ok);
            gm.savedAt = ImGui::GetTime();
            gm.savedOk = ok;
            if (ok) g_gamesDirty = true;
        }
    }
    if (gm.reqDeleteAll && g_msValid) {
        int n = 0;
        const std::vector<MouseProfileInfo> all = g_profiles;
        for (size_t k = 0; k < all.size(); k++)
            if (RemoveMouseProfile(g_msVid, g_msPid, all[k].titleId, ModelConfigPath().c_str())) n++;
        ModelOwnWriteDone();
        plat::Log("%d profile(s) deleted for %04X:%04X", n, g_msVid, g_msPid);
        plat::Toast("%s", n ? L4("Profils supprimés", "Profiles deleted", "Perfiles eliminados", "Perfis excluídos")
                            : L4("Aucun profil à supprimer", "No profile to delete", "Ningún perfil que eliminar", "Nenhum perfil para excluir"));
        g_gamesDirty = true;
    }
    if (gm.reqDelete && gm.selected >= 0 && g_msValid) {
        const uint32_t tid = g_games[gm.selected].tid;
        const bool ok = RemoveMouseProfile(g_msVid, g_msPid, tid, ModelConfigPath().c_str());
        ModelOwnWriteDone();
        plat::Log(ok ? "profile %08X deleted" : "FAILED to delete profile %08X", (unsigned)tid);
        plat::Toast("%s", ok ? L4("Profil supprimé", "Profile deleted", "Perfil eliminado", "Perfil excluído")
                             : L4("ÉCHEC de la suppression", "Delete FAILED", "ERROR al eliminar", "FALHA ao excluir"));
        if (ok) g_gamesDirty = true;
    }
}

}  // namespace

// ============================================================================
// Public
// ============================================================================

std::string ModelConfigPath() { return plat::WorkFile("X360Remap.json"); }

bool ModelValidateConfigJson(const std::string& json) {
    // A parse error leaves the tables untouched; a success replaces them, so
    // the next frame re-reads the working copy to be sure both match.
    const bool ok = LoadMappingsFromJson(json);
    g_cfgStamp = ~0ull;
    return ok;
}

void ModelWorkingCopyChanged() {
    g_cfgStamp = ~0ull;
    g_gamesDirty = true;
}

void ModelOwnWriteDone() {
    // The tables in memory already hold what was just written.
    g_cfgStamp = plat::FileStamp(ModelConfigPath());
    g_cfgGen++;
}

void ModelRefreshGames() { g_gamesDirty = true; }

int  ModelActiveTab() { return g_tab; }
void ModelOpenPad(int index) { g_padWanted = index; }
bool ModelPadViewOpen() { return g_padView >= 0; }
static std::string g_reportDemo;   // --open=report-demo: the console problem report page, for screenshots
void ModelDemoReport(const char* line) { g_reportDemo = line; }
static int g_quitDemo = 0;   // --open=quit-demo (1: header with the Quit button) / quit-ask-demo (2: the question)
void ModelDemoQuit(int stage) { g_quitDemo = stage; UiGlossySetQuitButton(true); }
static bool g_howToDemo = false;   // --open=howto-console0..4
void ModelDemoHowTo(int topic) { g_howToDemo = true; UiGlossyHowToTopic(topic); g_tab = 3; }
static bool g_portMapDemo = false;   // --open=portmap-demo: the console USB port assistant, sample ports
void ModelDemoPortMap() { g_portMapDemo = true; }
void ModelSetTab(int tab) { if (tab >= 0 && tab <= 5) g_tab = tab; }
void ModelGamesOpenDemo() { g_gamesOpenDemo = true; }
void ModelGamesFoldersDemo() { g_gamesFoldersDemo = true; }
void ModelGamesCoversDemo() { g_gamesCoversDemo = true; }
void ModelSelectGame(uint32_t titleId) { g_selectedTid = titleId; g_gamesDirty = true; }
void ModelSkipSplash() { g_skipSplash = true; }

void ModelRescanPcDevices() { g_pcScanWanted = true; }

std::vector<ModelPcDevice> ModelPcDevices() {
    std::vector<ModelPcDevice> out;
    const std::vector<KnownDeviceInfo> console = ListKnownDevices(plat::WorkFile("known_devices.txt").c_str());
    for (size_t i = 0; i < g_pcDevices.size(); i++) {
        const plat::PcDevice& d = g_pcDevices[i];
        ModelPcDevice v;
        v.vid = d.vid; v.pid = d.pid; v.kind = d.kind; v.name = d.name;
        bool known = false;
        for (size_t k = 0; k < console.size() && !known; k++)
            known = console[k].vid == d.vid && console[k].pid == d.pid && console[k].isMouse == (d.kind == 'M');
        const int a = PcAnswer(d.vid, d.pid, d.kind);
        v.state = known ? 3 : a == 1 ? 1 : a == 0 ? 2 : 0;
        out.push_back(v);
    }
    return out;
}

int ModelPcDevicesToAsk() {
    const std::vector<ModelPcDevice> all = ModelPcDevices();
    int n = 0;
    for (size_t i = 0; i < all.size(); i++) n += all[i].state == 0 && all[i].kind != 'G';
    return n;
}

void ModelAnswerPcDevice(uint16_t vid, uint16_t pid, char kind, bool same) {
    const std::string key = PcKey(vid, pid, kind);
    for (size_t i = 0; i < g_pcAnswers.size(); i++)
        if (g_pcAnswers[i].compare(0, key.size(), key) == 0) { g_pcAnswers.erase(g_pcAnswers.begin() + i); break; }
    g_pcAnswers.push_back(key + (same ? ":Y" : ":N"));
    std::string text;
    for (size_t i = 0; i < g_pcAnswers.size(); i++) text += g_pcAnswers[i] + "\r\n";
    plat::WriteWholeFile(plat::DataDir() + "pc_devices.txt", text);
    g_pcGen++;
    // Yes: this device becomes the one being set up, so the next change applies to it.
    if (same && kind == 'K') { g_kbVid = vid; g_kbPid = pid; }
    if (same && kind == 'M') { g_msVid = vid; g_msPid = pid; }
}

bool ModelKnownKeypadPresent() {
    for (size_t i = 0; i < g_keyboards.size(); i++)
        if (IsKnownKeypad(g_keyboards[i].vid, g_keyboards[i].pid)) return true;
    return false;
}

void* ModelBackgroundTexture() {
    return g_glossyTex[GA_BG_PAGE_HALF].present ? (void*)g_glossyTex[GA_BG_PAGE_HALF].tex : nullptr;
}
bool ModelCapturing() { return g_manual != nullptr || (g_wizard && g_wizard->IsActive()); }

static ModelDevice MakeDevice(const std::vector<Device>& list, bool valid, uint16_t vid, uint16_t pid) {
    ModelDevice d;
    memset(&d, 0, sizeof(d));
    const int i = valid ? IndexOf(list, vid, pid) : -1;
    if (i < 0) return d;
    d.valid = true;
    d.vid = vid; d.pid = pid;
    _snprintf(d.name, sizeof(d.name) - 1, "%s", list[i].name.c_str());
    return d;
}
ModelDevice ModelSelectedMouse()    { return MakeDevice(g_mice, g_msValid, g_msVid, g_msPid); }
ModelDevice ModelSelectedKeyboard() { return MakeDevice(g_keyboards, g_kbValid, g_kbVid, g_kbPid); }

bool ModelSelectedGame(uint32_t& titleId, std::string& name) {
    for (size_t i = 0; i < g_games.size(); i++) {
        if (g_games[i].tid != g_selectedTid) continue;
        titleId = g_games[i].tid;
        name = g_games[i].name;
        return true;
    }
    return false;
}

bool ModelGetMouseExtra(MouseExtra& out) {
    memset(&out, 0, sizeof(out));
    out.curveExponent = 1.5f;
    if (!g_msValid) return false;
    EnsureConfigLoaded();
    const HidDeviceMapping* m = FindMapping(g_msVid, g_msPid);
    if (!m) return true;
    out.adsSensitivity = m->adsSensitivity;
    out.directAimSmoothingMs = m->directAimSmoothingMs;
    out.curveType = (m->sensitivityCurveType == CURVE_EXPONENTIAL) ? 1 : 0;
    if (out.curveType == 1 && m->sensitivityCurveExponent > 0.0f) out.curveExponent = m->sensitivityCurveExponent;
    return true;
}

bool ModelSetMouseExtra(const MouseExtra& in) {
    if (!g_msValid) return false;
    const std::string path = ModelConfigPath();
    if (!LoadMappingsForUpdate(path)) return false;
    HidDeviceMapping* m = nullptr;
    for (size_t i = 0; i < g_dynamicMappings.size(); i++)
        if (g_dynamicMappings[i].vendorId == g_msVid && g_dynamicMappings[i].productId == g_msPid) m = &g_dynamicMappings[i];
    if (!m) {
        HidDeviceMapping fresh = {};
        fresh.vendorId = g_msVid;
        fresh.productId = g_msPid;
        g_dynamicMappings.push_back(fresh);
        m = &g_dynamicMappings.back();
    }
    m->adsSensitivity = (in.adsSensitivity > 0 && in.adsSensitivity <= 400 && in.adsSensitivity != 100) ? in.adsSensitivity : 0;
    m->directAimSmoothingMs = (in.directAimSmoothingMs > 0 && in.directAimSmoothingMs <= 200) ? in.directAimSmoothingMs : 0;
    m->sensitivityCurveType = (in.curveType == 1) ? CURVE_EXPONENTIAL : CURVE_LINEAR;
    m->sensitivityCurveExponent = (in.curveType == 1) ? in.curveExponent : 0.0f;
    const bool ok = SaveMappingsToFile(path);
    ModelOwnWriteDone();
    return ok;
}

void* ModelCreateTexture(const unsigned char* rgba, int w, int h) {
    if (!g_device || !rgba || w <= 0 || h <= 0) return nullptr;
    D3D11_TEXTURE2D_DESC desc;
    memset(&desc, 0, sizeof(desc));
    desc.Width = (UINT)w; desc.Height = (UINT)h;
    desc.MipLevels = 1; desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sub;
    sub.pSysMem = rgba; sub.SysMemPitch = (UINT)(w * 4); sub.SysMemSlicePitch = 0;
    ID3D11Texture2D* tex = nullptr;
    if (FAILED(g_device->CreateTexture2D(&desc, &sub, &tex)) || !tex) return nullptr;
    ID3D11ShaderResourceView* view = nullptr;
    g_device->CreateShaderResourceView(tex, nullptr, &view);
    tex->Release();
    return view;
}

// Released at the start of the next frame: the draw list of this frame may still hold the
// texture (a cover replaced while the carousel moves), and drawing a freed one crashes the driver.
static std::vector<void*> s_releaseLater;
void ModelReleaseTexture(void* texture) {
    if (texture) s_releaseLater.push_back(texture);
}
static void ReleaseOldTextures() {
    for (size_t i = 0; i < s_releaseLater.size(); i++) ((ID3D11ShaderResourceView*)s_releaseLater[i])->Release();
    s_releaseLater.clear();
}

void ModelInit(ID3D11Device* device) {
    g_device = device;
    MigrateXeniaLines();   // Xenia finds leave the console's camera file (shared camera lines spec)
    const int bad = CheckGlossyAssetTable();
    if (bad >= 0) plat::Log("glossy: manifest misaligned at entry %d", bad);
    int ok = 0;
    for (int i = 0; i < GA_COUNT; i++) {
        int w = 0, h = 0, comp = 0;
        unsigned char* px = bad < 0 ? stbi_load_from_memory(g_glossyAssets[i].data, g_glossyAssets[i].size, &w, &h, &comp, 4) : nullptr;
        if (px) {
            g_glossyTex[i].tex = (ImTextureID)ModelCreateTexture(px, w, h);
            g_glossyTex[i].w = w; g_glossyTex[i].h = h;
            g_glossyTex[i].present = g_glossyTex[i].tex != 0;
            stbi_image_free(px);
        }
        if (g_glossyTex[i].present) ok++;
        else plat::Log("glossy: FAILED texture %s", g_glossyAssets[i].name);
    }
    UiGlossySetTextures(g_glossyTex);
    plat::Log("glossy: %d/%d textures loaded", ok, (int)GA_COUNT);
    for (int i = 0; i < CONSOLE_ART_COUNT; i++) {
        int w = 0, h = 0, comp = 0;
        unsigned char* px = stbi_load_from_memory(g_consoleArt[i].data, g_consoleArt[i].size, &w, &h, &comp, 4);
        if (!px) continue;
        g_consoleArtTex[i].tex = (ImTextureID)ModelCreateTexture(px, w, h);
        g_consoleArtTex[i].w = w; g_consoleArtTex[i].h = h;
        g_consoleArtTex[i].present = g_consoleArtTex[i].tex != 0;
        stbi_image_free(px);
    }
    UiGlossySetConsoleArt(g_consoleArtTex);

    // First start: an empty configuration, exactly like the console Studio
    // ("[]" = no custom setting, the plugin applies its defaults).
    if (!plat::FileExists(ModelConfigPath())) plat::WriteWholeFile(ModelConfigPath(), "[]\n");
    RecoverConfigFromTmp(ModelConfigPath());
}

void ModelShutdown() {
    FreeCovers();
    g_games.clear();
    for (int i = 0; i < GA_COUNT; i++) {
        ModelReleaseTexture((void*)g_glossyTex[i].tex);
        g_glossyTex[i] = UiSkinTex();
    }
    UiGlossySetConsoleArt(0);
    for (int i = 0; i < CONSOLE_ART_COUNT; i++) {
        ModelReleaseTexture((void*)g_consoleArtTex[i].tex);
        g_consoleArtTex[i] = UiSkinTex();
    }
    delete g_wizard; g_wizard = nullptr;
    delete g_manual; g_manual = nullptr;
}

void ModelDrawPages(float w, float h) {
    ReleaseOldTextures();   // the previous frame is on screen: nothing draws them any more
    EnsureConfigLoaded();
    ScanPcDevicesIfWanted();
    {
        uint32_t tid; int32_t sens; bool inv;
        if (XeniaPlayTakeAim(tid, sens, inv)) SaveAimToProfile(tid, sens, inv);
    }
    SharedLinesPump();
    {   // once the library is known: fetch the shared camera lines of every game (at most daily per game)
        static bool s_wanted = false;
        if (!s_wanted && !g_games.empty() && plat::Settings().shareLines != 0) {   // not before the sharing question
            s_wanted = true;
            for (size_t i = 0; i < g_games.size(); i++) SharedLinesWant(g_games[i].tid);
        }
    }
    {   // the overlay's keyboard drawing shows the keys of the profile in play (the default one otherwise)
        const ModelDevice kb = ModelSelectedKeyboard();
        const HidDeviceMapping* m = kb.valid ? FindMapping(kb.vid, kb.pid) : nullptr;
        HidKeyMapEntry keys[MAX_MERGED_KEYS];
        const uint8_t n = m ? ResolveEffectiveKeyMap(m, XeniaPlayView().runningTitle, keys, MAX_MERGED_KEYS)
                            : GetDefaultKeyMap(keys, MAX_MERGED_KEYS);
        std::vector<uint8_t> hids;
        for (uint8_t i = 0; i < n; i++)
            if (keys[i].action && keys[i].code != 0x28 && keys[i].code != 0x29) hids.push_back(keys[i].code);   // Enter / Esc: menus
        PcOverlaySetKeys(hids);
    }
    RefreshDevices();
    // Selection kept by VID:PID so it survives a refreshed list; first device
    // of each list when the previous one is gone.
    g_msValid = IndexOf(g_mice, g_msVid, g_msPid) >= 0;
    if (!g_msValid && !g_mice.empty()) { g_msValid = true; g_msVid = g_mice[0].vid; g_msPid = g_mice[0].pid; }
    g_kbValid = IndexOf(g_keyboards, g_kbVid, g_kbPid) >= 0;
    if (!g_kbValid && !g_keyboards.empty()) { g_kbValid = true; g_kbVid = g_keyboards[0].vid; g_kbPid = g_keyboards[0].pid; }

    // The values on screen follow the file when it was replaced from outside
    // (pull, open, restore) or when another mouse is selected.
    {
        static uint32_t s_editorGen = 0;
        static uint16_t s_editorVid = 0, s_editorPid = 0;
        static bool     s_editorValid = false;
        if (s_editorGen != g_externalGen || s_editorVid != g_msVid || s_editorPid != g_msPid || s_editorValid != g_msValid) {
            s_editorGen = g_externalGen; s_editorVid = g_msVid; s_editorPid = g_msPid; s_editorValid = g_msValid;
            LoadMouseEditor();
        }
    }

    if (!UiGlossyReady()) {
        ImGui::SetCursorPos(ImVec2(40.0f, 40.0f));
        ImGui::TextUnformatted("X360Remap: textures could not be created (see X360RemapWindows.log).");
        return;
    }

    // Same five tabs, in the same order, as the header the console Studio draws (ui_glossy.cpp),
    // The Windows Games page holds Direct aim since 2026-12-09: no sixth tab.
    UiGlossySetExtraTab(nullptr);
    UiGlossySetFirstTabLabel("Remap");
    UiGlossySetGamesTabLabel(L4("Jeux", "Games", "Juegos", "Jogos"));
    AimPageTick();   // the pad profile follows key changes made on any page while playing
    if (g_quitDemo == 2) {
        if (DrawUiGlossyConfirm(Tr(STR_QUIT_T), Tr(STR_QUIT_TEXT), Tr(STR_QUIT), Tr(STR_QUIT_STAY), w, h) != 0) g_quitDemo = 1;
    } else if (!g_reportDemo.empty()) {
        if (DrawUiGlossyReport(g_reportDemo.c_str(), w, h) != 0) g_reportDemo.clear();
    } else if (WelcomeActive()) {
        DrawWelcomeWin(w, h);   // "where do you want to play?" until chosen (welcome_win.cpp)
    } else if (g_tab == 4) {
        GlossySupportModel sm;
        sm.version = kWinAppVersion;
        sm.pluginAlive = consync::State() == consync::LINK_CONNECTED;
        sm.releasesUrl = IsLinkIntact(kReleasesUrl, kReleasesUrlHash) ? kReleasesUrl : nullptr;
        sm.kofiUrl = IsLinkIntact(kKofiUrl, kKofiUrlHash) ? kKofiUrl : nullptr;
        sm.paypal = IsLinkIntact(kPayPalEmail, kPayPalEmailHash) ? kPayPalEmail : nullptr;
        sm.githubUrl = IsLinkIntact(kGithubUrl, kGithubUrlHash) ? kGithubUrl : nullptr;
        sm.youtubeUrl = IsLinkIntact(kYoutubeUrl, kYoutubeUrlHash) ? kYoutubeUrl : nullptr;
        DrawUiGlossySupport(sm, g_tab, w, h);
    } else if (g_portMapDemo) {
        static GlossyPortWizard wz = { 2, "Corona", "0x62 v2.5", 17559, true, 5, 2, { 1, 1, 0, 0, 0 }, { "3:0", "3:1" }, -1, false };
        const int c = DrawUiGlossyPortWizard(wz, w, h);
        if (c == 2 && wz.step < wz.stepCount) wz.state[wz.step++] = 2;   // demo: skip walks the steps
        if (c >= 11) wz.family = c - 10;
        if (g_portMapDemo && wz.step == 2) DrawUiGlossyPortToast("New USB port 2:0 recorded, it will be used for the mapping. Map all the ports of your console?", w, h);
    } else if (g_tab == 3 && g_howToDemo) {
        DrawUiGlossyHowTo(g_tab, w, h);
    } else if (g_tab == 3) {
        DrawGuidePageWin(w, h, g_tab);   // two paged tutorials (guide_win.cpp)
    } else if (g_tab == 2) {
        DrawOverlayPageWin(w, h, g_tab);   // the PC overlay over Xenia (pc_overlay_win), nothing sent to the console
    } else if (g_tab == 1 || g_tab == 5) {   // 5: the old Direct aim tab (--tab=5)
        g_tab = 1;
        DrawGamesPage(w, h);
    } else {
        g_tab = 0;
        if (g_padView >= 0) DrawPadPageWin(w, h);   // a USB controller of the console (pill of the device bar)
        if (g_padView < 0) DrawMappingPage(w, h);
    }

    std::string toast;
    float alpha = 1.0f;
    if (plat::CurrentToast(toast, alpha)) DrawUiGlossyToast(toast.c_str(), alpha, w, h);

    static double s_splashStart = -1.0;
    static bool   s_splashDone = false;
    if (!s_splashDone && !g_skipSplash) {
        if (s_splashStart < 0.0) s_splashStart = plat::Seconds();
        float t = (float)(plat::Seconds() - s_splashStart);
        if (t > 0.4f && t < 1.75f && (ImGui::GetIO().MouseClicked[0] || KeyCaptureHeldCode() >= 0)) {
            s_splashStart = plat::Seconds() - 1.75;
            t = 1.75f;
        }
        char ver[24];
        _snprintf(ver, sizeof(ver) - 1, "v%s", kWinAppVersion); ver[sizeof(ver) - 1] = 0;
        if (!DrawUiGlossySplash(t, w, h, ver)) s_splashDone = true;
    }
}
