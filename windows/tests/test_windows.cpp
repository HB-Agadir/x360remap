// Tests of the Windows-only logic, without a window and without a console.
//
//   test_windows.exe                 key table + settings round trip
//   test_windows.exe ftp <port>      + the FTP client and the safe write,
//                                    against tests/fake_aurora_ftp.py
//   test_windows.exe ftpcut <port>   server started with --cut-new-after:
//                                    the console file must stay untouched
//
// Build and run: tests\run_tests.ps1
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "../src/console_link.h"
#include "../src/live_watch.h"
#include "../src/install_win.h"
#include "../src/update_win.h"
#include "../src/platform_win.h"
#include "../src/key_capture_win.h"
#include "../src/xenia_games_win.h"
#include "../src/xenia_pad_win.h"
#include "../src/studio_flow_win.h"
#include "../src/pad_profile_win.h"
#include "../src/mouse_stick_win.h"
#include "../../X360Remap/mapping.h"
#include "../../X360Remap/hud_layout.h"
#include "../../X360Remap/camera_learn.h"
#include "../../application/config_writer.h"
#include "../../application/i18n.h"
#include "../src/status_devices_win.h"
#include "../src/shared_lines_win.h"

static int g_failed = 0, g_passed = 0;
#define CHECK(cond) do { if (cond) g_passed++; else { g_failed++; printf("FAILED line %d: %s\n", __LINE__, #cond); } } while (0)

// ---------------------------------------------------------------------------
static void TestKeyTable() {
    // Physical positions: the same scan code gives the same usage whatever the layout.
    CHECK(HidUsageFromScan(0x10, false, 'Q') == 0x14);     // key right of Tab (Q on QWERTY, A on AZERTY)
    CHECK(HidUsageFromScan(0x11, false, 'W') == 0x1A);
    CHECK(HidUsageFromScan(0x1E, false, 'A') == 0x04);
    CHECK(HidUsageFromScan(0x39, false, VK_SPACE) == 0x2C);
    CHECK(HidUsageFromScan(0x01, false, VK_ESCAPE) == 0x29);
    CHECK(HidUsageFromScan(0x02, false, '1') == 0x1E);
    CHECK(HidUsageFromScan(0x0B, false, '0') == 0x27);
    CHECK(HidUsageFromScan(0x3B, false, VK_F1) == 0x3A);
    CHECK(HidUsageFromScan(0x44, false, VK_F10) == 0x43);
    CHECK(HidUsageFromScan(0x57, false, VK_F11) == 0x44);
    CHECK(HidUsageFromScan(0x58, false, VK_F12) == 0x45);
    // Left / right modifiers
    CHECK(HidUsageFromScan(0x1D, false, VK_CONTROL) == 0xE0);
    CHECK(HidUsageFromScan(0x1D, true, VK_CONTROL) == 0xE4);
    CHECK(HidUsageFromScan(0x2A, false, VK_SHIFT) == 0xE1);
    CHECK(HidUsageFromScan(0x36, false, VK_SHIFT) == 0xE5);
    CHECK(HidUsageFromScan(0x38, false, VK_MENU) == 0xE2);
    CHECK(HidUsageFromScan(0x38, true, VK_MENU) == 0xE6);
    CHECK(HidUsageFromScan(0x5B, true, VK_LWIN) == 0xE3);
    // Numpad vs navigation block: same scan codes, the extended flag decides
    CHECK(HidUsageFromScan(0x47, false, VK_NUMPAD7) == 0x5F);
    CHECK(HidUsageFromScan(0x47, true, VK_HOME) == 0x4A);
    CHECK(HidUsageFromScan(0x48, true, VK_UP) == 0x52);
    CHECK(HidUsageFromScan(0x50, true, VK_DOWN) == 0x51);
    CHECK(HidUsageFromScan(0x4B, true, VK_LEFT) == 0x50);
    CHECK(HidUsageFromScan(0x4D, true, VK_RIGHT) == 0x4F);
    CHECK(HidUsageFromScan(0x1C, false, VK_RETURN) == 0x28);
    CHECK(HidUsageFromScan(0x1C, true, VK_RETURN) == 0x58);
    CHECK(HidUsageFromScan(0x35, true, VK_DIVIDE) == 0x54);
    CHECK(HidUsageFromScan(0x52, false, VK_NUMPAD0) == 0x62);
    CHECK(HidUsageFromScan(0x4F, false, VK_NUMPAD1) == 0x59);
    // Pause and Num Lock share a scan code
    CHECK(HidUsageFromScan(0x45, false, VK_PAUSE) == 0x48);
    CHECK(HidUsageFromScan(0x45, true, VK_NUMLOCK) == 0x53);
    CHECK(HidUsageFromScan(0x56, false, VK_OEM_102) == 0x64);

    // Every key of the plugin's default layout can be produced from the PC.
    HidKeyMapEntry defs[64];
    const uint8_t n = GetDefaultKeyMap(defs, 64);
    CHECK(n > 20);
    for (uint8_t i = 0; i < n; i++) {
        bool reachable = false;
        for (unsigned scan = 1; scan < 0x60 && !reachable; scan++)
            reachable = HidUsageFromScan(scan, false, 0) == defs[i].code || HidUsageFromScan(scan, true, 0) == defs[i].code;
        if (!reachable) printf("  default key 0x%02X not reachable\n", defs[i].code);
        CHECK(reachable);
    }

    // Labels: the abbreviations the shared page has icons for
    char buf[24];
    CHECK(strcmp(HidKeyLabel(0x2C, buf, sizeof(buf)), "SPACE") == 0);
    CHECK(strcmp(HidKeyLabel(0xE0, buf, sizeof(buf)), "L CTRL") == 0);
    CHECK(strcmp(HidKeyLabel(0x1E, buf, sizeof(buf)), "1") == 0);
    CHECK(strcmp(HidKeyLabel(0x45, buf, sizeof(buf)), "F12") == 0);
    CHECK(strcmp(HidKeyLabel(0x5D, buf, sizeof(buf)), "NUM 5") == 0);
    CHECK(HidKeyLabel(0x04, buf, sizeof(buf))[0] != '\0');
    // Tartarus factory layout (OpenTartarus)
    CHECK(strcmp(KeypadKeyLabel(0x1F), "02") == 0);
    CHECK(strcmp(KeypadKeyLabel(0x2C), "20") == 0);
    CHECK(strcmp(KeypadKeyLabel(0xE2), "THUMB") == 0);
    CHECK(KeypadKeyLabel(0x3A) == nullptr);
}

// ---------------------------------------------------------------------------
static std::string TempFile(const char* name) {
    char dir[MAX_PATH];
    GetTempPathA(MAX_PATH, dir);
    return std::string(dir) + name;
}

static std::string ReadAll(const std::string& path) {
    std::string out;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return out;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    fclose(f);
    return out;
}

// What the pages do when a setting changes, then: is the file exactly what the
// plugin's own parser and serializer produce (mapping.cpp)?
static void TestSettingsRoundTrip() {
    const std::string path = TempFile("x360remap_win_test.json");
    remove(path.c_str());

    // Acceptance 2: key 02 of the Tartarus (sends "2", usage 0x1F) bound to Y
    HidKeyMapEntry y;
    y.code = 0x1F;
    y.action = KEYACT_Y;
    CHECK(ApplyKeyboardMappingEntry(0x1532, 0x022B, y, path.c_str()));
    // Acceptance 3: mouse settings
    CHECK(ApplyMouseSettingsFull(0x1E7D, 0x2E22, 14000, true, 600, 3500, path.c_str(), 6000, 25));
    CHECK(ApplyMouseProfileFull(0x1E7D, 0x2E22, 0x41560817, 9000, false, 0, CURVE_EXPONENTIAL, 1.6f, "Modern Warfare 2",
                                3000, path.c_str(), STICKS_LEGACY, 0, 10));

    const std::string onDisk = ReadAll(path);
    CHECK(!onDisk.empty());
    CHECK(LoadMappingsFromJson(onDisk));
    // Re-read then re-written by the plugin's code: identical bytes.
    CHECK(SaveMappingsToJson() == onDisk);

    const HidDeviceMapping* kb = FindMapping(0x1532, 0x022B);
    CHECK(kb != nullptr);
    if (kb) {
        HidKeyMapEntry eff[MAX_MERGED_KEYS];
        uint8_t n = ResolveEffectiveKeyMap(kb, 0, eff, MAX_MERGED_KEYS);
        n = AddKeypadPreset(0x1532, 0x022B, eff, n, MAX_MERGED_KEYS);
        bool key02IsY = false, yElsewhere = false;
        for (uint8_t i = 0; i < n; i++) {
            if (eff[i].code == 0x1F && eff[i].action == KEYACT_Y) key02IsY = true;
            if (eff[i].code != 0x1F && eff[i].action == KEYACT_Y) yElsewhere = true;
        }
        CHECK(key02IsY);
        CHECK(!yElsewhere);   // the default key for Y (E) was freed
    }
    const HidDeviceMapping* ms = FindMapping(0x1E7D, 0x2E22);
    CHECK(ms != nullptr);
    if (ms) {
        CHECK(ms->mouseSensitivity == 14000);
        CHECK(ms->invertMouseY);
        CHECK(ms->antiDeadzone == 3500 && ms->antiDeadzoneY == 6000 && ms->smoothingMs == 25);
        CHECK(ms->profileCount == 1 && ms->profiles[0].titleId == 0x41560817);
        CHECK(ms->profiles[0].stickLayout == STICKS_LEGACY);
    }

    // Direct aim settings survive the file (ADS 25 % = four times slower)
    CHECK(LoadMappingsForUpdate(path));
    for (size_t i = 0; i < g_dynamicMappings.size(); i++)
        if (g_dynamicMappings[i].vendorId == 0x1E7D) { g_dynamicMappings[i].adsSensitivity = 25; g_dynamicMappings[i].directAimSmoothingMs = 12; }
    CHECK(SaveMappingsToFile(path));
    CHECK(LoadMappingsFromFile(path));
    const EffectiveMouseSettings eff = ResolveEffectiveMouseSettings(FindMapping(0x1E7D, 0x2E22), 0);
    CHECK(eff.adsSensitivity == 25 && eff.directAimSmoothingMs == 12);

    // A broken file is refused (never uploaded)
    CHECK(!LoadMappingsFromJson("[ { \"vid\": 1, "));
    CHECK(!LoadMappingsFromJson("{ \"vid\": 1 }"));
    remove(path.c_str());
}

static void TestRemoteGuards() {
    CHECK(IsStudioDir("/Hdd1/X360RemapStudio/"));
    CHECK(IsStudioDir("/Usb0/X360RemapStudio"));
    CHECK(!IsStudioDir("/Hdd1/"));
    CHECK(!IsStudioDir("/X360RemapStudio"));
    CHECK(!IsStudioDir("/Hdd1/X360RemapStudio/../Aurora"));
    CHECK(!IsStudioDir("/Hdd1/Aurora"));
    CHECK(IsPlainFileName("X360Remap.json"));
    CHECK(IsPlainFileName("enable_input_trace.txt"));
    CHECK(!IsPlainFileName("../launch.ini"));
    CHECK(!IsPlainFileName("sub/file.txt"));
    CHECK(!IsPlainFileName(""));
    CHECK(JoinRemote("/Hdd1/X360RemapStudio", "a.txt") == "/Hdd1/X360RemapStudio/a.txt");

    // The line of acceptance test 6 (MW3, Xenia Camera Finder)
    LearnedCamera cam;
    CHECK(CamParseLine("415608CB 4E77262A 00000000 82743CBC 82743CB8 -1 -1 deg Modern Warfare 3", &cam));
    CHECK(cam.titleId == 0x415608CB);
    CHECK(!CamParseLine("this is not a camera line", &cam));
}

// GitHub answer (same shape as /releases, newest first): a preview, then a
// release with a zip, then one with the two .xex attached.

// --- Shared camera lines (2026-12-17) -------------------------------------------
static const char* kMetroX = "v2 54510842 4B6AD04C 00000000 1 829B94E0 00000000 00000354 FFFFFFFC 1 -1 rad Metro 2033";
static const char* kMetroC = "v2 54510842 4B6AD04C 00A60000 2 82992208 00000014 00000354 FFFFFFFC 1 -1 rad Metro console";

static void TestSharedLineKeyIgnoresName() {
    std::string k1, n1, k2, n2; uint32_t t1 = 0, t2 = 0;
    CHECK(SharedLineKey(kMetroX, k1, n1, t1));
    CHECK(SharedLineKey("v2  54510842 4B6AD04C 00000000 1 829B94E0 00000000 00000354 FFFFFFFC 1 -1 rad  X", k2, n2, t2));
    CHECK(k1 == k2);
    CHECK(t1 == 0x54510842u);
    CHECK(n1 == "Metro 2033");
    CHECK(k1.find("Metro") == std::string::npos);
    CHECK(!SharedLineKey("# comment", k2, n2, t2));
    CHECK(!SharedLineKey("", k2, n2, t2));
}

static void TestParseSharedAnswer() {
    std::string k1, k2, n; uint32_t t;
    SharedLineKey(kMetroX, k1, n, t);
    SharedLineKey(kMetroC, k2, n, t);
    const std::vector<SharedEntry> e = ParseSharedAnswer("ok\n3 " + k1 + " | Metro 2033\n1 " + k2 + " | \n");
    CHECK(e.size() == 2);
    if (e.size() == 2) {
        CHECK(e[0].players == 3 && e[0].key == k1 && e[0].name == "Metro 2033");
        CHECK(e[1].players == 1 && e[1].key == k2 && e[1].name.empty());
    }
}

static void TestParseSharedAnswerGarbage() {
    CHECK(ParseSharedAnswer("<html><body>error</body></html>").empty());
    CHECK(ParseSharedAnswer("").empty());
    CHECK(ParseSharedAnswer("ok\nabc\n").empty());
    CHECK(ParseSharedAnswer("ok\n2 v2 54510842 4B6AD04C\n").empty());   // no " | "
    CHECK(ParseSharedAnswer("ok\n2 garbage | x\n").empty());            // not a parsable line
}

static void TestSharedPostBody() {
    CHECK(SharedPostBody(SHARED_XENIA, "0123456789abcdef0123456789abcdef", false, "v2 K", "Metro") ==
          "x360remap-cam 1\nplatform xenia\nid 0123456789abcdef0123456789abcdef\nwhy found\nkey v2 K\nname Metro\n");
    CHECK(SharedPostBody(SHARED_CONSOLE, "0123456789abcdef0123456789abcdef", true, "v2 K", "") ==
          "x360remap-cam 1\nplatform console\nid 0123456789abcdef0123456789abcdef\nwhy works\nkey v2 K\nname \n");
}

static void TestInstallSkipsExistingBuild() {
    std::string kx, kc, n; uint32_t t;
    SharedLineKey(kMetroX, kx, n, t);
    SharedLineKey(kMetroC, kc, n, t);
    std::string kOther, kOther2;
    SharedLineKey("v2 415608CB 4E6F2A10 01A40000 1 826E0A80 00000000 000035F4 FFFFFFFC -1 -1 deg MW3", kOther, n, t);
    SharedLineKey("v2 415608CB 4E6F2A10 01A40000 1 826E0B00 00000000 000035F4 FFFFFFFC -1 -1 deg MW3 b", kOther2, n, t);
    std::vector<std::string> local; local.push_back(kMetroC);
    std::vector<SharedEntry> shared;
    SharedEntry a = { 5, kx, "Metro 2033" };   // same build as the local line (stamp 4B6AD04C, size 0 vs A60000: see below)
    SharedEntry b = { kConfirmPlayers, kOther, "MW3" };
    SharedEntry c = { kConfirmPlayers + 1, kOther2, "MW3 b" };   // same build as b, more players: wins
    SharedEntry d = { kConfirmPlayers - 1, "v2 11111111 00000001 00000000 0 00001000 00000000 00000000 00000000 1 -1 deg", "low" };
    shared.push_back(a); shared.push_back(b); shared.push_back(c); shared.push_back(d);
    // Metro's console line has image size 00A60000 and the Xenia one 00000000: not the same build
    // by SameBuild, so give the local copy the Xenia key itself to test the "already has a line" rule.
    local.push_back(kx);
    const std::vector<std::string> add = SharedToInstall(local, shared);
    CHECK(add.size() == 1);
    if (add.size() == 1) CHECK(add[0].find("826E0B00") != std::string::npos && add[0].find("MW3 b") != std::string::npos);
}


static void TestXeniaFindsFromLog() {
    const std::string log = std::string("[1] start\n[2] RESULT: ") + kMetroX + "\n[3] noise RESULT\n[4] RESULT: " + kMetroX +
        "\n[5] RESULT: v2 415608CB 4E6F2A10 01A40000 1 826E0A80 00000000 000035F4 FFFFFFFC -1 -1 deg MW3\n[6] RESULT: nothing usable found\n";
    const std::vector<std::string> k = XeniaFindsFromLog(log);
    CHECK(k.size() == 2);
}

static void TestMigrateXeniaFinds() {
    std::string kx, n; uint32_t t;
    SharedLineKey(kMetroX, kx, n, t);
    std::vector<std::string> console, xenia, finds(1, kx);
    console.push_back("# header");
    console.push_back(kMetroX);
    console.push_back(kMetroC);
    CHECK(MigrateXeniaFinds(console, xenia, finds) == 1);
    CHECK(console.size() == 2 && console[0] == "# header" && console[1] == kMetroC);
    CHECK(xenia.size() == 1 && xenia[0] == kMetroX);
}

static void TestMigrateXeniaFindsIdempotent() {
    std::string kx, n; uint32_t t;
    SharedLineKey(kMetroX, kx, n, t);
    std::vector<std::string> console, xenia, finds(1, kx);
    console.push_back(kMetroC);
    xenia.push_back(kMetroX);
    CHECK(MigrateXeniaFinds(console, xenia, finds) == 0);
    CHECK(console.size() == 1 && xenia.size() == 1);
    std::vector<std::string> none(1, "v2 11111111 00000001 00000000 0 00001000 00000000 00000000 00000000 1 -1 deg");
    CHECK(MigrateXeniaFinds(console, xenia, none) == 0);
    // in both files already: dropped from the console list, not added twice
    console.push_back(kMetroX);
    CHECK(MigrateXeniaFinds(console, xenia, finds) == 1);
    CHECK(console.size() == 1 && xenia.size() == 1);
}


static void TestSharedStateRoundTrip() {
    SharedState st;
    st.id = "0123456789abcdef0123456789abcdef";
    SharedMark(st.sent, SHARED_XENIA, "v2 K1");
    SharedMark(st.tried, SHARED_CONSOLE, "v2 K2");
    SharedMark(st.worked, SHARED_CONSOLE, "v2 K2");
    const SharedState back = ParseSharedState(FormatSharedState(st));
    CHECK(back.id == st.id);
    CHECK(back.sent == st.sent && back.tried == st.tried && back.worked == st.worked);
    CHECK(SharedHas(back.tried, SHARED_CONSOLE, "v2 K2") && !SharedHas(back.tried, SHARED_XENIA, "v2 K2"));
}

static void TestSharedStateNoResend() {
    SharedState st;
    CHECK(SharedShouldSend(st, SHARED_XENIA, "v2 K", false));
    SharedMark(st.sent, SHARED_XENIA, "v2 K");
    CHECK(!SharedShouldSend(st, SHARED_XENIA, "v2 K", false));
    CHECK(SharedShouldSend(st, SHARED_CONSOLE, "v2 K", false));   // platforms apart
    CHECK(SharedShouldSend(st, SHARED_XENIA, "v2 K", true));      // "works" is its own send
    SharedMark(st.worked, SHARED_XENIA, "v2 K");
    CHECK(!SharedShouldSend(st, SHARED_XENIA, "v2 K", true));
}

static void TestSharedCacheRoundTrip() {
    std::string kx, kc, n; uint32_t t;
    SharedLineKey(kMetroX, kx, n, t);
    SharedLineKey(kMetroC, kc, n, t);
    std::vector<SharedCacheGame> c(2);
    c[0].title = 0x54510842; c[0].platform = SHARED_XENIA; c[0].when = 1000;
    SharedEntry e1 = { 3, kx, "Metro 2033" }; c[0].entries.push_back(e1);
    c[1].title = 0x54510842; c[1].platform = SHARED_CONSOLE; c[1].when = 90000;   // fetched, nothing shared
    const std::vector<SharedCacheGame> back = ParseSharedCache(FormatSharedCache(c));
    CHECK(back.size() == 2);
    if (back.size() == 2) {
        CHECK(back[0].title == 0x54510842u && back[0].platform == SHARED_XENIA && back[0].when == 1000);
        CHECK(back[0].entries.size() == 1 && back[0].entries[0].key == kx && back[0].entries[0].players == 3);
        CHECK(back[1].platform == SHARED_CONSOLE && back[1].entries.empty());
    }
    CHECK(SharedCacheFresh(1000, 1000 + 86399));
    CHECK(!SharedCacheFresh(1000, 1000 + 86400));
    CHECK(ParseSharedCache("garbage\nmore").empty());
}


static void TestSharedRowFor() {
    // a line tried from the shared store and not yet confirmed: "It works" (review 2026-12-17)
    CHECK(SharedRowFor(true, true, false, 1, false) == ROW_TEST_WORKS);
    CHECK(SharedRowFor(true, true, true, 1, false) == ROW_TEST_DONE);
    CHECK(SharedRowFor(true, true, false, kConfirmPlayers, false) == ROW_CONFIRMED);
    CHECK(SharedRowFor(true, false, false, 1, false) == ROW_MINE);
    CHECK(SharedRowFor(true, false, false, kConfirmPlayers + 1, false) == ROW_MINE_CONFIRMED);
    CHECK(SharedRowFor(false, false, false, kConfirmPlayers, true) == ROW_OTHER_EXISTS);
    CHECK(SharedRowFor(false, false, false, kConfirmPlayers, false) == ROW_CONFIRMED);
    CHECK(SharedRowFor(false, false, false, kConfirmPlayers - 1, false) == ROW_TEST_TRY);
    CHECK(SharedRowFor(false, true, false, 2, false) == ROW_TEST_TRY);    // tried, then put back: offer it again
    CHECK(SharedRowFor(false, true, true, 2, false) == ROW_TEST_DONE);
}

static void TestSharedOwnLinesSkipsXenia() {
    std::vector<std::string> console, xenia;
    console.push_back(kMetroX);   // brought back by a Receive before the next Send
    console.push_back(kMetroC);
    xenia.push_back(kMetroX);
    const std::vector<SharedOwn> own = SharedOwnLines(console, xenia);
    CHECK(own.size() == 2);
    int nx = 0, nc = 0;
    for (size_t i = 0; i < own.size(); i++) (own[i].platform == SHARED_XENIA ? nx : nc)++;
    CHECK(nx == 1 && nc == 1);
}

static void TestSharedKept() {
    SharedState st;
    SharedKeep(st, SHARED_CONSOLE, kMetroC);
    const SharedState back = ParseSharedState(FormatSharedState(st));
    LearnedCamera c;
    CHECK(CamParseLine(kMetroC, &c));
    CHECK(SharedKeptFor(back, SHARED_CONSOLE, c) == kMetroC);
    CHECK(SharedKeptFor(back, SHARED_XENIA, c).empty());
    SharedKeep(st, SHARED_CONSOLE, kMetroC);   // kept once
    CHECK(st.kept.size() == 1);
}

static void TestReleaseParse() {
    const char* json =
        "[{\"id\":3,\"name\":\"X360Remap_1.3-preview_pre12\",\"prerelease\":true,\"draft\":false,\"published_at\":\"2026-10-18T10:15:41Z\","
        "\"html_url\":\"https://github.com/x/y/releases/tag/p\",\"assets\":[{\"name\":\"X360Remap_1.3-preview_pre12.zip\",\"browser_download_url\":\"https://a/pre12.zip\"}]},"
        "{\"id\":2,\"name\":\"\",\"tag_name\":\"v1.2\",\"prerelease\":false,\"draft\":false,\"assets\":[{\"name\":\"X360Remap_v1.2.zip\",\"browser_download_url\":\"https://a/v12.zip\"}]},"
        "{\"id\":1,\"name\":\"v0.1\",\"prerelease\":false,\"assets\":[{\"name\":\"X360Remap.xex\",\"browser_download_url\":\"https://a/p.xex\"},"
        "{\"name\":\"X360RemapStudio.xex\",\"browser_download_url\":\"https://a/s.xex\"}]}]";
    ReleaseInfo r;
    CHECK(ParseNewestRelease(json, true, r) && r.id == 3 && r.prerelease && r.zipUrl == "https://a/pre12.zip");
    CHECK(ParseNewestRelease(json, false, r) && r.id == 2 && r.name == "v1.2" && r.zipUrl == "https://a/v12.zip");
    const char* xexOnly = "[{\"id\":1,\"name\":\"v0.1\",\"prerelease\":false,\"assets\":[{\"name\":\"X360Remap.xex\",\"browser_download_url\":\"https://a/p.xex\"},"
                          "{\"name\":\"X360RemapStudio.xex\",\"browser_download_url\":\"https://a/s.xex\"}]}]";
    CHECK(ParseNewestRelease(xexOnly, false, r) && r.pluginUrl == "https://a/p.xex" && r.studioUrl == "https://a/s.xex" && r.zipUrl.empty());
    // V1.3_pre_13 on GitHub: the Windows zip is listed before the console zip
    const char* both = "[{\"id\":4,\"tag_name\":\"V1.3_pre_13\",\"prerelease\":false,\"assets\":["
                       "{\"name\":\"X360RemapStudio-1.3-pre16-win64.zip\",\"browser_download_url\":\"https://a/win.zip\"},"
                       "{\"name\":\"X360Remap_1.3-preview_pre13.zip\",\"browser_download_url\":\"https://a/pre13.zip\"}]}]";
    CHECK(ParseNewestRelease(both, false, r) && r.zipUrl == "https://a/pre13.zip");
    CHECK(!ParseNewestRelease("{\"message\":\"rate limit\"}", true, r));
}

// Install & repair: the launch.ini change touches one line, nothing else.
static void TestLaunchIniFix() {
    std::string oldL, newL, fixed;
    // 1. the line points to a file that no longer exists (tester case)
    const std::string a = "[Paths]\r\nDefault = Hdd:\\App\\Aurora\\Aurora.xex\r\n\r\n[Plugins]\r\nplugin1 = Hdd:\\Old\\X360Remap.xex ; mine\r\nplugin2 = Hdd:\\xbdm.xex\r\n\r\n[Settings]\r\nfakelive = true\r\n";
    CHECK(ProposeLaunchIniFix(a, "Hdd:\\Old\\X360Remap.xex", kPluginDashPath, oldL, newL, fixed));
    CHECK(oldL == "plugin1 = Hdd:\\Old\\X360Remap.xex ; mine");
    CHECK(newL == "plugin1 = Hdd:\\X360Remap.xex");
    CHECK(fixed == "[Paths]\r\nDefault = Hdd:\\App\\Aurora\\Aurora.xex\r\n\r\n[Plugins]\r\nplugin1 = Hdd:\\X360Remap.xex\r\nplugin2 = Hdd:\\xbdm.xex\r\n\r\n[Settings]\r\nfakelive = true\r\n");
    // 2. no line: the first empty slot is used
    const std::string b = "[Plugins]\nplugin1 = Hdd:\\xbdm.xex\nplugin2 =\nplugin3 =\n[Settings]\n";
    CHECK(ProposeLaunchIniFix(b, "", kPluginDashPath, oldL, newL, fixed));
    CHECK(fixed == "[Plugins]\nplugin1 = Hdd:\\xbdm.xex\nplugin2 = Hdd:\\X360Remap.xex\nplugin3 =\n[Settings]\n");
    // 3. no free slot written: a new pluginN line at the end of the section
    const std::string c = "[Plugins]\r\nplugin1 = Hdd:\\xbdm.xex\r\n\r\n[Settings]\r\nx = 1\r\n";
    CHECK(ProposeLaunchIniFix(c, "", kPluginDashPath, oldL, newL, fixed));
    CHECK(oldL.empty() && newL == "plugin2 = Hdd:\\X360Remap.xex");
    CHECK(fixed == "[Plugins]\r\nplugin1 = Hdd:\\xbdm.xex\r\nplugin2 = Hdd:\\X360Remap.xex\r\n\r\n[Settings]\r\nx = 1\r\n");
    // 4. already right: nothing to change
    const std::string d = "[Plugins]\r\nplugin1 = Hdd:\\X360Remap.xex\r\n";
    CHECK(!ProposeLaunchIniFix(d, "Hdd:\\X360Remap.xex", kPluginDashPath, oldL, newL, fixed));
    // 6. plugin1..plugin5 all taken by other plugins: nothing proposed (DashLaunch has 5 slots)
    const std::string full = "[Plugins]\r\nplugin1 = Hdd:\\a.xex\r\nplugin2 = Hdd:\\b.xex\r\nplugin3 = Hdd:\\c.xex\r\n"
                             "plugin4 = Hdd:\\d.xex\r\nplugin5 = Hdd:\\e.xex\r\n";
    CHECK(!ProposeLaunchIniFix(full, "", kPluginDashPath, oldL, newL, fixed));
    // 5. no [Plugins] section
    CHECK(ProposeLaunchIniFix("[Settings]\nx = 1", "", kPluginDashPath, oldL, newL, fixed));
    CHECK(fixed == "[Settings]\nx = 1\n[Plugins]\nplugin1 = Hdd:\\X360Remap.xex\n");
    // 7. Studio on the USB stick (HB 2026-12-12): the launch.ini line and Aurora's device follow it
    CHECK(PluginDashPath("/Usb0/X360RemapStudio/") == "Usb:\\X360Remap.xex");
    CHECK(PluginDashPath("/Hdd1/X360RemapStudio/") == "Hdd:\\X360Remap.xex");
    CHECK(AuroraDeviceName("/Usb0/X360RemapStudio/") == "Usb0");
    CHECK(AuroraSetupScript("Usb0").find("WHERE DeviceName = 'Usb0'") != std::string::npos);
    CHECK(ProposeLaunchIniFix(d, "Hdd:\\X360Remap.xex", "Usb:\\X360Remap.xex", oldL, newL, fixed));
    CHECK(newL == "plugin1 = Usb:\\X360Remap.xex");
}

// ---------------------------------------------------------------------------
static const char* kDir = "/Hdd1/X360RemapStudio/";

static void TestFtpInstall(FtpClient& ftp) {
    std::string err, data;
    bool found = false;
    const std::string ini = "[Plugins]\r\nplugin1 = Hdd:\\Gone\\X360Remap.xex\r\nplugin2 = Hdd:\\xbdm.xex\r\n";
    CHECK(ftp.Upload("/Hdd1/launch.ini", ini, err));
    CHECK(PluginFtpPath(kDir) == "/Hdd1/X360Remap.xex");
    ftp.Delete(PluginFtpPath(kDir), err);
    // a plugin left in X360RemapStudio\ (old layout) does not count
    CHECK(SafeWriteFile(ftp, kDir, "X360Remap.xex", "old", false, std::string(), true).result == SAFE_OK);

    InstallCheck c;
    CHECK(CheckInstall(ftp, kDir, c, err));
    CHECK(c.iniFound && c.iniFtpPath == "/Hdd1/launch.ini");
    CHECK(c.diag.diag == DIAG_FILE_MISSING);
    CHECK(!c.pluginPresent && !c.fixOffered);   // plugin not at the root yet

    // install, as the app does (safe write at the root of the drive)
    const SafeWriteOutcome w = SafeWriteAt(ftp, PluginFtpPath(kDir), std::string(4096, 'P'), false, std::string(), true);
    CHECK(w.result == SAFE_OK);
    CHECK(ftp.Download("/Hdd1/X360Remap.xex", data, found, err) && found && data == std::string(4096, 'P'));
    CHECK(CheckInstall(ftp, kDir, c, err));
    CHECK(c.pluginPresent && c.fixOffered);
    CHECK(c.fixNewLine == "plugin1 = Hdd:\\X360Remap.xex");

    // changed on the console between the check and the yes: nothing written
    CHECK(ftp.Upload("/Hdd1/launch.ini", ini + "; edited\r\n", err));
    SafeWriteOutcome f = WriteLaunchIni(ftp, c.iniFtpPath, c.iniText, c.fixedIni);
    CHECK(f.result == SAFE_CONFLICT);
    CHECK(ftp.Download("/Hdd1/launch.ini", data, found, err) && data == ini + "; edited\r\n");

    CHECK(ftp.Upload("/Hdd1/launch.ini", ini, err));
    f = WriteLaunchIni(ftp, c.iniFtpPath, c.iniText, c.fixedIni);
    CHECK(f.result == SAFE_OK);
    CHECK(ftp.Download("/Hdd1/launch.ini", data, found, err) && data == c.fixedIni);
    CHECK(ftp.Download("/Hdd1/launch.ini.bak", data, found, err) && found && data == ini);
    CHECK(CheckInstall(ftp, kDir, c, err) && c.diag.diag == DIAG_LINE_OK && !c.fixOffered);

    // only launch.ini can be written this way
    CHECK(WriteLaunchIni(ftp, "/Hdd1/Aurora/Aurora.xex", "", "x").result == SAFE_ERROR);
    CHECK(WriteLaunchIni(ftp, "/Hdd1/X360RemapStudio/../launch.ini", ini, "x").result == SAFE_ERROR);

    // backup before an update: the settings, not the .xex
    std::vector<std::pair<std::string, std::string> > files;
    CHECK(DownloadStudioSettings(ftp, kDir, files, err));
    bool json = false, xex = false;
    for (size_t i = 0; i < files.size(); i++) {
        json = json || files[i].first == "X360Remap.json";
        xex = xex || files[i].first == "X360Remap.xex";
    }
    CHECK(json && !xex);

    // Aurora: the setup script lands in Aurora's utility scripts, ASCII only,
    // and the check sees "\X360RemapStudio" in its settings
    CHECK(InstallAuroraScript(ftp, kDir, err));
    CHECK(ftp.Download(kAuroraScriptPath, data, found, err) && found && data == AuroraSetupScript());
    for (size_t i = 0; i < data.size(); i++) CHECK((unsigned char)data[i] < 128);
    CHECK(data.find("INSERT INTO Config.ScanPaths") != std::string::npos && data.find("'Applications'") != std::string::npos);
    ftp.MakeDir("/Game/Data", err);
    ftp.MakeDir("/Game/Data/Databases", err);
    CHECK(ftp.Upload("/Game/Data/Databases/settings.db", std::string("SQLite format 3...\\Games..."), err));
    CHECK(CheckInstall(ftp, kDir, c, err) && c.auroraChecked && !c.auroraHasStudio);
    CHECK(ftp.Upload("/Game/Data/Databases/settings.db", std::string("SQLite format 3...\\X360RemapStudio..Applications"), err));
    CHECK(CheckInstall(ftp, kDir, c, err) && c.auroraHasStudio);

    // the Studio's cover: only in its own folders, the picture before it kept as .bak
    const std::string cover(5000, 'C');
    const std::string gd = "/Game/Data/GameData/";
    CHECK(ftp.Upload(gd + "00000000_000000E3/GC00000000.asset", "empty", err));
    CHECK(InstallStudioCover(ftp, cover, err) == 2);
    CHECK(ftp.Download(gd + "00000000_000000E3/GC00000000.asset", data, found, err) && found && data == cover);
    CHECK(ftp.Download(gd + "00000000_000000E3/GC00000000.asset.bak", data, found, err) && found && data == "empty");
    CHECK(ftp.Download(gd + "00000000_0000012C/GC00000000.asset", data, found, err) && found && data == cover);
    CHECK(ftp.Download(gd + "00000000_00000028/GC00000000.asset", data, found, err) && !found);   // another homebrew
    CHECK(ftp.Download(gd + "00000000_00000029/GC00000000.asset", data, found, err) && !found);   // a longer folder name
    CHECK(InstallStudioCover(ftp, cover, err) == 2);                                               // again: unchanged is fine
    std::string db;
    CHECK(ftp.Download("/Game/Data/Databases/content.db", db, found, err) && found);
    CHECK(ftp.Upload("/Game/Data/Databases/content.db", "not a database", err));
    CHECK(InstallStudioCover(ftp, cover, err) == 0);                                               // the Studio is not in Aurora
    CHECK(ftp.Upload("/Game/Data/Databases/content.db", db, err));

    // first install: the Studio folder is created, and creating it again is fine
    CHECK(ftp.MakeDir("/Hdd1/X360RemapStudioTest/", err));
    CHECK(ftp.MakeDir("/Hdd1/X360RemapStudioTest/", err));
    CHECK(ftp.Upload("/Hdd1/X360RemapStudioTest/a.txt", "x", err));
    ftp.Delete("/Hdd1/X360RemapStudioTest/a.txt", err);

    ftp.Delete(JoinRemote(kDir, "X360Remap.xex"), err);
    ftp.Delete("/Hdd1/launch.ini", err);
    ftp.Delete("/Hdd1/launch.ini.bak", err);
}

static bool Fetch(FtpClient& ftp, const char* name, std::string& data, bool& found) {
    std::string err;
    return ftp.Download(JoinRemote(kDir, name), data, found, err);
}

static void TestFtp(int port) {
    FtpClient ftp;
    std::string err;
    CHECK(ftp.Connect("127.0.0.1", port, "xboxftp", "xboxftp", err));
    if (!ftp.IsOpen()) { printf("  cannot connect: %s\n", err.c_str()); return; }

    std::vector<std::string> names;
    CHECK(ftp.ListNames(kDir, names, err));
    bool hasJson = false;
    for (size_t i = 0; i < names.size(); i++) hasJson = hasJson || names[i] == "X360Remap.json";
    CHECK(hasJson);

    std::string original, data;
    bool found = false;
    CHECK(Fetch(ftp, "X360Remap.json", original, found) && found);
    CHECK(Fetch(ftp, "does_not_exist.txt", data, found) && !found);

    // Acceptance 1: nothing changed -> nothing sent, file byte-identical
    SafeWriteOutcome o = SafeWriteFile(ftp, kDir, "X360Remap.json", original, true, original, false);
    CHECK(o.result == SAFE_UNCHANGED);
    CHECK(Fetch(ftp, "X360Remap.json", data, found) && data == original);

    // Normal push: new content, verified, previous kept as .bak, no .new left
    const std::string v2 = "[\n    {\n        \"vid\": 5426,\n        \"pid\": 555\n    }\n]";
    o = SafeWriteFile(ftp, kDir, "X360Remap.json", v2, true, original, false);
    CHECK(o.result == SAFE_OK);
    if (o.result != SAFE_OK) printf("  push error: %s\n", o.err.c_str());
    CHECK(Fetch(ftp, "X360Remap.json", data, found) && data == v2);
    CHECK(Fetch(ftp, "X360Remap.json.bak", data, found) && found && data == original);
    CHECK(Fetch(ftp, "X360Remap.json.new", data, found) && !found);

    // Acceptance 4: edited on the console since our last download -> conflict, nothing written
    const std::string consoleEdit = "[\n    {\n        \"vid\": 1,\n        \"pid\": 2\n    }\n]";
    CHECK(ftp.Upload(JoinRemote(kDir, "X360Remap.json"), consoleEdit, err));
    const std::string v3 = "[]";
    o = SafeWriteFile(ftp, kDir, "X360Remap.json", v3, true, v2, false);
    CHECK(o.result == SAFE_CONFLICT);
    CHECK(o.consoleData == consoleEdit);
    CHECK(Fetch(ftp, "X360Remap.json", data, found) && data == consoleEdit);
    // "Keep mine": forced, and the console version is the .bak
    o = SafeWriteFile(ftp, kDir, "X360Remap.json", v3, true, v2, true);
    CHECK(o.result == SAFE_OK);
    CHECK(Fetch(ftp, "X360Remap.json", data, found) && data == v3);
    CHECK(Fetch(ftp, "X360Remap.json.bak", data, found) && data == consoleEdit);

    // A file that does not exist yet on the console
    std::string ignored;
    ftp.Delete(JoinRemote(kDir, "camera_addresses.txt"), ignored);
    const std::string cams = "415608CB 4E77262A 00000000 82743CBC 82743CB8 -1 -1 deg Modern Warfare 3\n";
    o = SafeWriteFile(ftp, kDir, "camera_addresses.txt", cams, false, std::string(), false);
    CHECK(o.result == SAFE_OK);
    CHECK(Fetch(ftp, "camera_addresses.txt", data, found) && data == cams);

    // Never outside the Studio folder
    o = SafeWriteFile(ftp, "/Hdd1/", "launch.ini", "x", false, std::string(), true);
    CHECK(o.result == SAFE_ERROR);
    o = SafeWriteFile(ftp, kDir, "../launch.ini", "x", false, std::string(), true);
    CHECK(o.result == SAFE_ERROR);
    CHECK(Fetch(ftp, "../launch.ini", data, found) && !found);

    TestFtpInstall(ftp);

    // Back to the starting content for the next run
    o = SafeWriteFile(ftp, kDir, "X360Remap.json", original, false, std::string(), true);
    CHECK(o.result == SAFE_OK);
}

// Acceptance 5: the network is cut in the middle of the upload.
static void TestFtpCut(int port) {
    FtpClient ftp;
    std::string err, original, data;
    bool found = false;
    CHECK(ftp.Connect("127.0.0.1", port, "xboxftp", "xboxftp", err));
    if (!ftp.IsOpen()) return;
    CHECK(Fetch(ftp, "X360Remap.json", original, found) && found);

    std::string big = "[";
    for (int i = 0; i < 400; i++) big += "\n    { \"vid\": 1, \"pid\": 2 },";
    big += "\n    { \"vid\": 3, \"pid\": 4 }\n]";
    const SafeWriteOutcome o = SafeWriteFile(ftp, kDir, "X360Remap.json", big, true, original, false);
    CHECK(o.result == SAFE_ERROR);
    printf("  cut reported as: %s\n", o.err.c_str());

    FtpClient again;
    CHECK(again.Connect("127.0.0.1", port, "xboxftp", "xboxftp", err));
    if (!again.IsOpen()) return;
    bool f2 = false;
    CHECK(again.Download(JoinRemote(kDir, "X360Remap.json"), data, f2, err) && f2 && data == original);
}

// Release zip unpacked in the process (no tar.exe): stored and deflated
// entries, folders, and an entry trying to leave the folder.
static void TestExtractZip() {
    static const char good[] =
        "\x50\x4b\x03\x04\x14\x00\x00\x00\x00\x00\x00\x00\x21\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x0e\x00\x00\x00\x58\x33"
        "\x36\x30\x52\x65\x6d\x61\x70\x2d\x31\x2e\x33\x2f\x50\x4b\x03\x04\x14\x00\x00\x00\x08\x00\x00\x00\x21\x00\xe0\xd0\xc1\x88\x71\x01"
        "\x00\x00\x04\x28\x00\x00\x1b\x00\x00\x00\x58\x33\x36\x30\x52\x65\x6d\x61\x70\x2d\x31\x2e\x33\x2f\x58\x33\x36\x30\x52\x65\x6d\x61"
        "\x70\x2e\x78\x65\x78\x8b\x70\x8d\x30\x62\x60\x64\x62\x66\x61\x65\x63\xe7\xe0\xe4\xe2\xe6\xe1\xe5\xe3\x17\x10\x14\x12\x16\x11\x15"
        "\x13\x97\x90\x94\x92\x96\x91\x95\x93\x57\x50\x54\x52\x56\x51\x55\x53\xd7\xd0\xd4\xd2\xd6\xd1\xd5\xd3\x37\x30\x34\x32\x36\x31\x35"
        "\x33\xb7\xb0\xb4\xb2\xb6\xb1\xb5\xb3\x77\x70\x74\x72\x76\x71\x75\x73\xf7\xf0\xf4\xf2\xf6\xf1\xf5\xf3\x0f\x08\x0c\x0a\x0e\x09\x0d"
        "\x0b\x8f\x88\x8c\x8a\x8e\x89\x8d\x8b\x4f\x48\x4c\x4a\x4e\x49\x4d\x4b\xcf\xc8\xcc\xca\xce\xc9\xcd\xcb\x2f\x28\x2c\x2a\x2e\x29\x2d"
        "\x2b\xaf\xa8\xac\xaa\xae\xa9\xad\xab\x6f\x68\x6c\x6a\x6e\x69\x6d\x6b\xef\xe8\xec\xea\xee\xe9\xed\xeb\x9f\x30\x71\xd2\xe4\x29\x53"
        "\xa7\x4d\x9f\x31\x73\xd6\xec\x39\x73\xe7\xcd\x5f\xb0\x70\xd1\xe2\x25\x4b\x97\x2d\x5f\xb1\x72\xd5\xea\x35\x6b\xd7\xad\xdf\xb0\x71"
        "\xd3\xe6\x2d\x5b\xb7\x6d\xdf\xb1\x73\xd7\xee\x3d\x7b\xf7\xed\x3f\x70\xf0\xd0\xe1\x23\x47\x8f\x1d\x3f\x71\xf2\xd4\xe9\x33\x67\xcf"
        "\x9d\xbf\x70\xf1\xd2\xe5\x2b\x57\xaf\x5d\xbf\x71\xf3\xd6\xed\x3b\x77\xef\xdd\x7f\xf0\xf0\xd1\xe3\x27\x4f\x9f\x3d\x7f\xf1\xf2\xd5"
        "\xeb\x37\x6f\xdf\xbd\xff\xf0\xf1\xd3\xe7\x2f\x5f\xbf\x7d\xff\xf1\xf3\xd7\xef\x3f\x7f\xff\xfd\x1f\xf5\xff\xa8\xff\x47\xfd\x3f\xea"
        "\xff\x51\xff\x8f\xfa\x7f\xd4\xff\xa3\xfe\x1f\xf5\xff\xa8\xff\x47\xfd\x3f\xea\xff\x51\xff\x8f\xfa\x7f\xd4\xff\xa3\xfe\x1f\xf5\xff"
        "\xa8\xff\x47\xfd\x3f\xea\xff\x51\xff\x8f\xfa\x7f\xd4\xff\xa3\xfe\x1f\xf5\xff\xa8\xff\x47\xfd\x3f\xea\xff\x51\xff\x8f\xfa\x7f\xd4"
        "\xff\xa3\xfe\x1f\xf5\xff\xa8\xff\x47\xfd\x3f\xea\xff\x51\xff\x8f\xfa\x7f\x28\xfa\x1f\x00\x50\x4b\x03\x04\x14\x00\x00\x00\x00\x00"
        "\x00\x00\x21\x00\x86\xa6\x10\x36\x05\x00\x00\x00\x05\x00\x00\x00\x18\x00\x00\x00\x58\x33\x36\x30\x52\x65\x6d\x61\x70\x2d\x31\x2e"
        "\x33\x2f\x72\x65\x61\x64\x6d\x65\x2e\x74\x78\x74\x68\x65\x6c\x6c\x6f\x50\x4b\x01\x02\x14\x00\x14\x00\x00\x00\x00\x00\x00\x00\x21"
        "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x0e\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x80\x01\x00\x00\x00\x00\x58"
        "\x33\x36\x30\x52\x65\x6d\x61\x70\x2d\x31\x2e\x33\x2f\x50\x4b\x01\x02\x14\x00\x14\x00\x00\x00\x08\x00\x00\x00\x21\x00\xe0\xd0\xc1"
        "\x88\x71\x01\x00\x00\x04\x28\x00\x00\x1b\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x80\x01\x2c\x00\x00\x00\x58\x33\x36\x30\x52"
        "\x65\x6d\x61\x70\x2d\x31\x2e\x33\x2f\x58\x33\x36\x30\x52\x65\x6d\x61\x70\x2e\x78\x65\x78\x50\x4b\x01\x02\x14\x00\x14\x00\x00\x00"
        "\x00\x00\x00\x00\x21\x00\x86\xa6\x10\x36\x05\x00\x00\x00\x05\x00\x00\x00\x18\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x80\x01"
        "\xd6\x01\x00\x00\x58\x33\x36\x30\x52\x65\x6d\x61\x70\x2d\x31\x2e\x33\x2f\x72\x65\x61\x64\x6d\x65\x2e\x74\x78\x74\x50\x4b\x05\x06"
        "\x00\x00\x00\x00\x03\x00\x03\x00\xcb\x00\x00\x00\x11\x02\x00\x00\x00\x00";
    static const char evil[] =
        "\x50\x4b\x03\x04\x14\x00\x00\x00\x00\x00\x00\x00\x21\x00\x83\x16\xdc\x8c\x01\x00\x00\x00\x01\x00\x00\x00\x0b\x00\x00\x00\x2e\x2e"
        "\x2f\x65\x76\x69\x6c\x2e\x74\x78\x74\x78\x50\x4b\x01\x02\x14\x00\x14\x00\x00\x00\x00\x00\x00\x00\x21\x00\x83\x16\xdc\x8c\x01\x00"
        "\x00\x00\x01\x00\x00\x00\x0b\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x80\x01\x00\x00\x00\x00\x2e\x2e\x2f\x65\x76\x69\x6c\x2e"
        "\x74\x78\x74\x50\x4b\x05\x06\x00\x00\x00\x00\x01\x00\x01\x00\x39\x00\x00\x00\x2a\x00\x00\x00\x00\x00";
    const std::string goodZip = TempFile("x360remap_test_good.zip"), evilZip = TempFile("x360remap_test_evil.zip");
    const std::string dir = TempFile("x360remap_test_unzip");
    FILE* f = fopen(goodZip.c_str(), "wb"); fwrite(good, 1, sizeof(good) - 1, f); fclose(f);
    f = fopen(evilZip.c_str(), "wb"); fwrite(evil, 1, sizeof(evil) - 1, f); fclose(f);
    CHECK(plat::ExtractZip(goodZip, dir));
    const std::string x = ReadAll(dir + "\\X360Remap-1.3\\X360Remap.xex");
    CHECK(x.size() == 10244 && x.compare(0, 4, "XEX2") == 0 && (unsigned char)x[4 + 255] == 255);
    CHECK(ReadAll(dir + "\\X360Remap-1.3\\readme.txt") == "hello");
    CHECK(!plat::ExtractZip(evilZip, dir + "\\inner"));
    CHECK(ReadAll(dir + "\\evil.txt").empty());
    std::string damaged(good, sizeof(good) - 1);
    damaged[damaged.size() / 2] ^= 0x55;
    f = fopen(goodZip.c_str(), "wb"); fwrite(damaged.data(), 1, damaged.size(), f); fclose(f);
    CHECK(!plat::ExtractZip(goodZip, dir + "\\damaged"));
}

void TestLiveWatch(int xbdmPort) {
    CHECK(livewatch::DebugStrText("debugstr thread=7 lf string=X360Remap_LOG:a b") == "X360Remap_LOG:a b");
    CHECK(livewatch::DebugStrText("create thread=7") == "create thread=7");
    CHECK(livewatch::JsonHex("{\r\n  \"logBuffer\": \"9150abcd\",\r\n  \"logBufferLen\": \"00000010\"", "logBuffer") == 0x9150abcd);
    CHECK(livewatch::JsonHex("{}", "logBuffer") == 0);
    uint32_t v = 0;
    std::vector<std::string> ctx(1, "Msr=0x1 R1=0x7000AB00");
    CHECK(livewatch::ContextValue(ctx, "r1", v) && v == 0x7000AB00);
    CHECK(!livewatch::ContextValue(ctx, "sr1", v));
    CHECK(livewatch::ExceptionThread("exception code=0xc0000005 thread=0xfb000050 address=0x800bdf80 read=0x19 first") == 0xfb000050);
    CHECK(livewatch::ExceptionThread("create thread=0xfb000050") == 0);

    XbdmConn x;
    std::string err, mem;
    CHECK(x.Connect("127.0.0.1", xbdmPort, 2000, err));
    CHECK(x.GetMem(0x1000, 3, mem) && mem == "hi\n");
    x.Close();

    livewatch::Params p;
    p.host = "127.0.0.1"; p.xbdmPort = xbdmPort; p.ftpPort = 1; p.remoteDir = "/Hdd1/X360RemapStudio/";
    char tmp[MAX_PATH];
    GetTempPathA(MAX_PATH, tmp);
    p.outDir = std::string(tmp) + "x360remap_live_test";
    CreateDirectoryA(p.outDir.c_str(), nullptr);
    livewatch::Start(p);
    for (int i = 0; i < 50 && livewatch::Get().lines < 7; i++) Sleep(100);
    const livewatch::Snapshot live = livewatch::Get();
    CHECK(live.consoleAlive && live.notifyUp);
    std::string joined;
    for (size_t i = 0; i < live.tail.size(); i++) joined += live.tail[i] + "\n";
    CHECK(joined.find("X360Remap_LOG:hello") != std::string::npos);
    const std::string report = livewatch::SaveReport();
    livewatch::Stop();
    std::ifstream in(report.c_str(), std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(text.find("thread 7:") != std::string::npos && text.find("X360Remap_LOG:hello") != std::string::npos);
    std::ifstream cap(live.capturePath.c_str(), std::ios::binary);
    const std::string capture((std::istreambuf_iterator<char>(cap)), std::istreambuf_iterator<char>());
    CHECK(capture.find("X360Remap_LOG:hello") != std::string::npos);   // on disk at once
    // The two "hello" lines are counted as one plus a note, unless a "[watch]" line of the
    // other thread landed between them (seen once in 4 runs, 2026-11-12): then both are written.
    const size_t firstHello = capture.find("X360Remap_LOG:hello");
    CHECK(capture.find("repeated 1 more times") != std::string::npos ||
          capture.find("X360Remap_LOG:hello", firstHello + 1) != std::string::npos);
    CHECK(capture.find("faulting thread") != std::string::npos && capture.find("Msr=0x1") != std::string::npos);
}

void TestWatchDeath(int xbdmPort, bool rebooted) {
    livewatch::Params p;
    p.host = "127.0.0.1"; p.xbdmPort = xbdmPort; p.ftpPort = 1; p.remoteDir = "/Hdd1/X360RemapStudio/";
    char tmp[MAX_PATH];
    GetTempPathA(MAX_PATH, tmp);
    p.outDir = std::string(tmp) + "x360remap_live_test";
    CreateDirectoryA(p.outDir.c_str(), nullptr);
    livewatch::Start(p);
    for (int i = 0; i < (rebooted ? 90 : 150) && livewatch::Get().reportPath.empty(); i++) Sleep(100);
    const livewatch::Snapshot live = livewatch::Get();
    livewatch::Stop();
    if (rebooted) { CHECK(live.reportPath.empty() && !live.consoleAlive); return; }
    CHECK(!live.reportPath.empty() && !live.deathTime.empty() && !live.consoleAlive);
    std::ifstream in(live.reportPath.c_str(), std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(text.find("time of death: " + live.deathTime) != std::string::npos);
    CHECK(text.find("console stopped answering") != std::string::npos);
}

void TestHudLayout() {
	char label[7];
	HudKeyLabel(0x60, label, sizeof(label)); CHECK(strcmp(label, "8") == 0);      // keypad 8
	HudKeyLabel(0x1A, label, sizeof(label)); CHECK(strcmp(label, "W") == 0);
	HudKeyLabel(0xE5, label, sizeof(label)); CHECK(strcmp(label, "RSHFT") == 0);
	HudKeyLabel(0x45, label, sizeof(label)); CHECK(strcmp(label, "F12") == 0);
	HudKeyLabel(0x27, label, sizeof(label)); CHECK(strcmp(label, "0") == 0);
	HudCap caps[HUD_MAX_CAPS];
	uint8_t codes[40];
	for (int i = 0; i < 40; i++) codes[i] = (uint8_t)(0x04 + i);
	codes[1] = codes[0];   // a key bound twice shows once
	int w = 0, h = 0;
	uint8_t actions[40] = { 1, 2, 5 };
	const int n = HudLayout(codes, actions, 40, caps, 420, 0, 35, &w, &h);
	CHECK(n == HUD_MAX_CAPS);
	CHECK(w <= 420);
	for (int i = 0; i < n; i++) CHECK(caps[i].x + caps[i].w <= 420);
	CHECK(caps[1].code == 0x06 && caps[1].action == 5);
	CHECK(h > 0 && h <= 6 * 35);
	CHECK(HudLayout(codes, actions, 0, caps, 420, 0, 35, &w, &h) == 0 && h == 0);
	CHECK(HudLayout(codes, actions, 8, caps, 420, 60, 38, &w, &h) == 7 && caps[1].w == 60 && caps[6].y == 38);
	CHECK(strcmp(HudActionLabel(1), "A") == 0 && strcmp(HudActionLabel(8), "RT") == 0 && HudActionLabel(200)[0] == 0);
}

// The console's address comes from the router: when the saved one stops answering, the
// scan's only other console is taken; a NAS or two consoles are never picked.
void TestPickMovedConsole() {
    std::vector<FoundFtp> found(3);
    found[0].ip = "192.168.1.5";   found[0].banner = "220 NAS FTP ready";
    found[1].ip = "192.168.1.100"; found[1].banner = "220 FtpDll Ready";
    found[2].ip = "192.168.1.101"; found[2].banner = "220 whatever"; found[2].xbdm = true;
    CHECK(PickMovedConsole(found, "192.168.1.100") == "192.168.1.101");   // the saved one is skipped
    CHECK(PickMovedConsole(found, "192.168.1.101") == "192.168.1.100");
    CHECK(PickMovedConsole(found, "192.168.1.102").empty());             // two consoles: the user chooses
    found.resize(1);
    CHECK(PickMovedConsole(found, "192.168.1.102").empty());             // only a NAS
    CHECK(PickMovedConsole(std::vector<FoundFtp>(), "192.168.1.102").empty());
}

// Devices of X360Remap_status.json (2026-11-28): original Xbox controllers listed first.
static void TestStatusDevices() {
    CHECK(StatusDeviceKind("keyboard") == 'k' && StatusDeviceKind("mouse") == 'm');
    CHECK(StatusDeviceKind("controller") == 'c' && StatusDeviceKind("xbox") == 'x' && StatusDeviceKind("tablet") == 0);
    const char devs[3] = { 'c', 'x', 'k' };
    const uint16_t vids[3] = { 0x0079, 0x0000, 0x046D }, pids[3] = { 0x0006, 0x3601, 0xC33A };
    uint16_t v[4], p[4];
    const int n = PadsXboxFirst(devs, vids, pids, 3, v, p, 4);
    CHECK(n == 2 && v[0] == 0 && p[0] == 0x3601 && v[1] == 0x79 && p[1] == 6);
}

// ---------------------------------------------------------------------------
// Xenia files of the Direct aim page (xenia_games_win.cpp)
static void PutBe32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void PutLe32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

// A minimal XEX2 header: two optional headers, the second the execution info.
static std::vector<uint8_t> FakeXex(uint32_t titleId) {
    std::vector<uint8_t> x(0x200, 0);
    memcpy(&x[0], "XEX2", 4);
    PutBe32(&x[0x14], 2);
    PutBe32(&x[0x18], 0x00010001); PutBe32(&x[0x1C], 0);
    PutBe32(&x[0x20], 0x00040006); PutBe32(&x[0x24], 0x100);
    PutBe32(&x[0x100 + 0x0C], titleId);
    return x;
}

static std::string TempPath(const char* name) {
    char dir[MAX_PATH];
    GetTempPathA(MAX_PATH, dir);
    return std::string(dir) + name;
}

static void WriteBytes(const std::string& path, const std::vector<uint8_t>& b) {
    std::ofstream f(path, std::ios::binary);
    f.write((const char*)b.data(), (std::streamsize)b.size());
}

// A controller set up from the PC (2026-12-12): the entry is written with its axes, the
// plugin's own parser reads it back, and the buttons can then be saved on it.
static void TestPadEntryFromPc() {
    const std::string path = TempPath("x360r_pad_from_pc.json");
    { std::ofstream f(path); f << "[]"; }
    // unknown controller: X/Y left stick, Z/Rz right stick, Rx/Ry triggers
    std::vector<uint16_t> usages; usages.push_back(0x30); usages.push_back(0x31); usages.push_back(0x32);
    usages.push_back(0x35); usages.push_back(0x39);   // 0x39 hat: not an axis
    HidAxisMapEntry axes[6];
    const int n = plat::PadEntryAxes(0x1234, 0x5678, usages, axes);
    CHECK(n == 4);
    CHECK(CreatePadEntry(0x1234, 0x5678, axes, n, path.c_str()));
    CHECK(LoadMappingsFromFile(path));
    const HidDeviceMapping* m = FindMapping(0x1234, 0x5678);
    CHECK(m && m->axisMapCount == 4);
    if (m && m->axisMapCount == 4) CHECK(m->axisMap[3].usage == 0x35 && m->axisMap[3].field == &ButtonsReport::rz);
    int btn[PAD_CELLS];
    for (int i = 0; i < PAD_CELLS; i++) btn[i] = i;
    CHECK(ApplyPadButtons(0x1234, 0x5678, btn, nullptr, 0, path.c_str()));
    PadConfig cfg;
    CHECK(ReadPadConfig(0x1234, 0x5678, cfg, path.c_str()) && cfg.hasAxes && cfg.btnIdx[0] == 0 && cfg.btnIdx[16] == 16);
    // an entry that already has axes is kept as it is
    HidAxisMapEntry one[1] = { axes[0] };
    CHECK(CreatePadEntry(0x1234, 0x5678, one, 1, path.c_str()));
    CHECK(LoadMappingsFromFile(path) && FindMapping(0x1234, 0x5678) && FindMapping(0x1234, 0x5678)->axisMapCount == 4);
    // a controller of the SDL list gets the list's axes (2563:0575 "PS3 Controller": axes 0 1 2 3)
    const int k = plat::PadEntryAxes(0x2563, 0x0575, usages, axes);
    CHECK(k == 4);
    DeleteFileA(path.c_str());
    // guided capture: the axis that moved most, past 0.35, and not one already taken
    std::vector<plat::PcAxisValue> base, now;
    const plat::PcAxisValue b0 = { 0x30, 0.5f }, b1 = { 0x31, 0.5f }, b2 = { 0x32, 0.5f };
    base.push_back(b0); base.push_back(b1); base.push_back(b2);
    now = base; now[0].v = 1.0f; now[1].v = 0.6f;   // stick pushed right, a little up
    std::vector<uint16_t> taken;
    CHECK(plat::PickMovedAxis(base, now, taken) == 0x30);
    taken.push_back(0x30);
    CHECK(plat::PickMovedAxis(base, now, taken) == 0);   // Y moved 0.1 only
    now[2].v = 0.0f;
    CHECK(plat::PickMovedAxis(base, now, taken) == 0x32);
    // line for GitHub: gen_known_controllers.py's GUID form and DirectInput axis numbers
    int cells[PAD_CELLS];
    for (int i = 0; i < PAD_CELLS; i++) cells[i] = -1;
    cells[0] = 1; cells[1] = 2; cells[10] = 9;   // A = b1, B = b2, START = b9; no d-pad buttons: the hat
    HidAxisMapEntry ax[2];
    ax[0].usage = 0x30; ax[0].field = &ButtonsReport::x;
    ax[1].usage = 0x35; ax[1].field = &ButtonsReport::rz;   // Rz, 4th present axis (X Y Z Rz) = a3
    std::vector<uint16_t> pres; pres.push_back(0x35); pres.push_back(0x30); pres.push_back(0x31); pres.push_back(0x32);
    const std::string line = plat::SdlMappingLine(0x2563, 0x0575, "PS3, Controller", cells, ax, 2, pres);
    CHECK(line == "03000000632500007505000000000000,PS3  Controller,leftx:a0,righty:a3,a:b1,b:b2,start:b9,"
                  "dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,platform:Windows,");
}

static void TestRecentToml() {
    const std::string t =
        "[0]\nlast_run_time = 1795433804\npath = 'D:\\xbox\\ISO\\Metro 2033 (extrait)\\Default.xex'\ntitle_name = 'Metro 2033'\n\n"
        "[1]\nlast_run_time = 7\npath = \"D:\\\\xbox\\\\Assassin's Creed\\\\default.xex\"\ntitle_name = \"Assassin's Creed\"\n\n"
        "[2]\nlast_run_time = 9\ntitle_name = 'No path'\n\n"
        "[3]\r\npath = 'C:\\a.xex'\r\ntitle_name = 'Modern Warfare\xC2\xAE 3'\r\n";
    const std::vector<XeniaGame> g = ParseRecentToml(t);
    CHECK(g.size() == 3);
    if (g.size() == 3) {
        CHECK(g[0].path == "D:\\xbox\\ISO\\Metro 2033 (extrait)\\Default.xex");
        CHECK(g[0].name == "Metro 2033" && g[0].lastRun == 1795433804LL);
        CHECK(g[1].path == "D:\\xbox\\Assassin's Creed\\default.xex");
        CHECK(g[1].name == "Assassin's Creed" && g[1].lastRun == 7);
        CHECK(g[2].path == "C:\\a.xex" && g[2].name == "Modern Warfare\xC2\xAE 3");   // CRLF, UTF-8 kept
    }
    CHECK(ParseRecentToml("garbage = = \n[[[").empty());
    CHECK(ParseRecentToml("").empty());
}

// Games page: the game folders' files (an .iso by its file name, an extracted game by its folder).
// STFS package header as the console writes it: magic, content type (0x344), Title ID (0x360),
// display name UTF-16BE (0x411).
static std::vector<uint8_t> FakeStfs(const char* magic, uint32_t type, uint32_t tid, const char* name) {
    std::vector<uint8_t> h(0x2000, 0);
    memcpy(h.data(), magic, 4);
    PutBe32(&h[0x344], type);
    PutBe32(&h[0x360], tid);
    for (size_t i = 0; name[i]; i++) h[0x411 + i * 2 + 1] = (uint8_t)name[i];
    return h;
}

static void TestStfsGame() {
    uint32_t tid = 0; std::string name;
    std::vector<uint8_t> god = FakeStfs("LIVE", 0x7000, 0x4D5307E6, "Gears of War 2");
    CHECK(StfsGameInfo(god.data(), god.size(), &tid, &name) && tid == 0x4D5307E6 && name == "Gears of War 2");
    std::vector<uint8_t> xbla = FakeStfs("PIRS", 0xD0000, 0x584109EB, "Limbo");
    CHECK(StfsGameInfo(xbla.data(), xbla.size(), &tid, &name) && tid == 0x584109EB && name == "Limbo");
    std::vector<uint8_t> con = FakeStfs("CON ", 0x7000, 0x41560914, "");
    CHECK(StfsGameInfo(con.data(), con.size(), &tid, &name) && tid == 0x41560914 && name.empty());
    std::vector<uint8_t> save = FakeStfs("CON ", 0x1, 0x41560914, "Save");    // a saved game: not a game
    CHECK(!StfsGameInfo(save.data(), save.size(), &tid, &name));
    CHECK(!StfsGameInfo(god.data(), 0x400, &tid, &name));                  // cut short
    std::vector<uint8_t> junk = god; memcpy(junk.data(), "XEX2", 4);
    CHECK(!StfsGameInfo(junk.data(), junk.size(), &tid, &name));
}

static void TestMouseToStick() {
    EffectiveMouseSettings e = {};
    e.mouseSensitivity = 10000;
    MouseStickState s;
    MouseStickReset(&s);
    int32_t x = 0, y = 0;
    MouseToStick(e, &s, 10, 4, 1000, &x, &y);
    CHECK(x == 12500 && y == -5000);                   // counts * sensitivity / 8; mouse down = stick down
    MouseToStick(e, &s, 100, 0, 1016, &x, &y);
    CHECK(x == 32767 && s.carryX == 125000 - 32767);   // past the edge: kept for the next reads
    MouseToStick(e, &s, 0, 0, 1032, &x, &y);
    CHECK(x == 32767);                                 // the carry turns on after the hand stops
    e.invertMouseY = true;
    MouseStickReset(&s);
    MouseToStick(e, &s, 0, 4, 1000, &x, &y);
    CHECK(y == 5000);
    e = EffectiveMouseSettings();
    e.deadzone = 3000;
    MouseStickReset(&s);
    MouseToStick(e, &s, 1, 0, 1000, &x, &y);           // default sensitivity 10000: 1250, under the dead zone
    CHECK(x == 0);
    // GIMX: the console's GimxMouseToStick, dt from the calls
    e = EffectiveMouseSettings();
    e.gimxOn = true; e.gimxDeadZone = 0.0f; e.gimxMultX = e.gimxMultY = 1.0f; e.gimxExponent = 1.0f; e.gimxBuffer = 1;
    MouseStickReset(&s);
    MouseToStick(e, &s, 10, 0, 5000, &x, &y);          // first call: 16 ms
    GimxState g; GimxReset(&g);
    int32_t gx = 0, gy = 0;
    GimxMouseToStick(e, &g, 10, 0, 16, &gx, &gy);
    CHECK(x == gx && y == gy && x > 0);
}

static void TestXeniaFps() {
    float f = 0.0f;
    // Xenia Canary's title with a game (EmulatorWindow::UpdateTitle), with and without a speed note
    CHECK(XeniaGameInTitle("xenia-canary (canary_experimental@a1b2c3) | [41560914 v1.0.0.12] Call of Duty <Vulkan> | 59.94 FPS", &f) && f > 59.93f && f < 59.95f);
    CHECK(XeniaGameInTitle("xenia-canary | [4D5307E6] Halo 3 <D3D12> | 30.00 FPS (@2.00x)", &f) && f > 29.99f && f < 30.01f);
    // HB's build of 2026-09-22: a game but no FPS in the title
    CHECK(XeniaGameInTitle("Xenia-canary (canary_experimental@c9c8e483b on Sep 22 2026) | [54510842 v0.0.0.1] Metro 2033 <Direct3D 12 - RTV/DSV - XAudio2>", &f) && f < 0.0f);
    CHECK(!XeniaGameInTitle("xenia-canary (canary_experimental@a1b2c3) <Vulkan>", &f));   // no game
    CHECK(!XeniaGameInTitle("Xenia Camera Finder", &f));
}

static void TestCoverFrontUrl() {
    // XboxUnity's answer: the official cover wins over an earlier fan one, and http becomes https
    const std::string json = "[{\"titleid\":\"4D5307E6\",\"official\":false,\"front\":\"http:\\/\\/assets.xboxunity.net\\/api\\/boxartfront\\/1298\"},"
                             "{\"titleid\":\"4D5307E6\",\"official\":true,\"front\":\"http:\\/\\/assets.xboxunity.net\\/api\\/boxartfront\\/225\"}]";
    const std::vector<std::string> urls = CoverFrontUrls(json);
    CHECK(urls.size() == 2 && urls[0] == "https://assets.xboxunity.net/api/boxartfront/225" && urls[1] == "https://assets.xboxunity.net/api/boxartfront/1298");
    CHECK(CoverFrontUrls("[{\"official\":false,\"front\":\"http://a/1\"},{\"front\":\"\"}]") == std::vector<std::string>(1, "https://a/1"));
    CHECK(CoverFrontUrls("[]").empty());
    CHECK(CoverFrontUrls("not json").empty());
}

static void TestScanGameFolder() {
    CHECK(GameNameFromPath("D:\\Games\\Halo 3 (USA).iso") == "Halo 3 (USA)");
    CHECK(GameNameFromPath("D:\\Games\\Metro 2033\\Default.xex") == "Metro 2033");
    CHECK(GameNameFromPath("D:\\Games\\Crackdown.xex") == "Crackdown");
    const std::string root = TempPath("x360remap_scan_test2\\");
    CreateDirectoryA(root.c_str(), nullptr);
    CreateDirectoryA((root + "Metro").c_str(), nullptr);
    CreateDirectoryA((root + "Metro\\deep").c_str(), nullptr);
    CreateDirectoryA((root + "Metro\\deep\\deeper").c_str(), nullptr);
    WriteBytes(root + "Halo (USA).iso", std::vector<uint8_t>(64, 0));
    WriteBytes(root + "Metro\\default.xex", FakeXex(0x4D5307E6));
    WriteBytes(root + "readme.txt", std::vector<uint8_t>(4, 'x'));
    CreateDirectoryA((root + "Metro\\deep\\deeper\\deepest").c_str(), nullptr);
    WriteBytes(root + "Metro\\deep\\deeper\\deepest\\inside.iso", std::vector<uint8_t>(64, 0));   // inside an extracted game: skipped
    WriteBytes(root + "Metro\\launcher.xex", FakeXex(0x4D5307E6));   // a second .xex of the same game: skipped
    // a console Content tree 5 levels down: <game>\\Content\\0000000000000000\\<Title ID>\\000D0000\\<header>
    CreateDirectoryA((root + "CM").c_str(), nullptr);
    CreateDirectoryA((root + "CM\\Content").c_str(), nullptr);
    CreateDirectoryA((root + "CM\\Content\\0000000000000000").c_str(), nullptr);
    CreateDirectoryA((root + "CM\\Content\\0000000000000000\\58410B83").c_str(), nullptr);
    CreateDirectoryA((root + "CM\\Content\\0000000000000000\\58410B83\\000D0000").c_str(), nullptr);
    WriteBytes(root + "CM\\Content\\0000000000000000\\58410B83\\000D0000\\FC667D58", FakeStfs("LIVE", 0xD0000, 0x58410B83, "Charlie Murder"));
    // Games on Demand: <game>/<Title ID>/00007000/<header> and its .data folder (3 levels down)
    CreateDirectoryA((root + "GoW2").c_str(), nullptr);
    CreateDirectoryA((root + "GoW2\\4D5307E6").c_str(), nullptr);
    CreateDirectoryA((root + "GoW2\\4D5307E6\\00007000").c_str(), nullptr);
    CreateDirectoryA((root + "GoW2\\4D5307E6\\00007000\\ABCDEF0123.data").c_str(), nullptr);
    WriteBytes(root + "GoW2\\4D5307E6\\00007000\\ABCDEF0123", FakeStfs("LIVE", 0x7000, 0x4D5307E6, "Gears of War 2"));
    WriteBytes(root + "GoW2\\4D5307E6\\00007000\\ABCDEF0123.data\\Data0000", FakeStfs("LIVE", 0x7000, 1, "not a header"));
    // Xbox Live Arcade, and a saved game that must not show
    CreateDirectoryA((root + "584109EB").c_str(), nullptr);
    CreateDirectoryA((root + "584109EB\\000D0000").c_str(), nullptr);
    WriteBytes(root + "584109EB\\000D0000\\LIMBO0001", FakeStfs("PIRS", 0xD0000, 0x584109EB, "Limbo"));
    WriteBytes(root + "584109EB\\000D0000\\SAVE0001", FakeStfs("CON ", 0x1, 0x584109EB, "Save"));
    std::vector<XeniaGame> g = ScanGameFolder(root.substr(0, root.size() - 1));
    std::sort(g.begin(), g.end(), [](const XeniaGame& a, const XeniaGame& b) { return a.name < b.name; });
    CHECK(g.size() == 5);
    if (g.size() == 5) {
        CHECK(g[0].name == "Charlie Murder" && g[0].titleId == 0x58410B83);
        CHECK(g[1].name == "Gears of War 2" && g[1].titleId == 0x4D5307E6 && g[1].path == root + "GoW2\\4D5307E6\\00007000\\ABCDEF0123");
        CHECK(g[2].name == "Halo (USA)" && g[2].titleId == 0 && g[2].path == root + "Halo (USA).iso");
        CHECK(g[3].name == "Limbo" && g[3].titleId == 0x584109EB);
        CHECK(g[4].name == "Metro" && g[4].titleId == 0x4D5307E6 && g[4].path == root + "Metro\\default.xex");
    }
    CHECK(TitleIdFromFile(root + "584109EB\\000D0000\\LIMBO0001") == 0x584109EB);   // Xenia's recent list can hold one
    CHECK(ScanGameFolder(root + "missing").empty());
}

static void TestTitleIdXex() {
    const std::vector<uint8_t> x = FakeXex(0x54510842);
    CHECK(TitleIdFromXex(x.data(), x.size()) == 0x54510842);
    std::vector<uint8_t> bad = x; bad[3] = '1';
    CHECK(TitleIdFromXex(bad.data(), bad.size()) == 0);                 // not XEX2
    bad = x; PutBe32(&bad[0x24], 0x1F8);
    CHECK(TitleIdFromXex(bad.data(), bad.size()) == 0);                 // execution info past the end
    bad = x; PutBe32(&bad[0x14], 0x10000000);
    CHECK(TitleIdFromXex(bad.data(), bad.size()) == 0);                 // header count past the end
    CHECK(TitleIdFromXex(x.data(), 10) == 0);
    CHECK(TitleIdFromXex(nullptr, 0) == 0);
}

static void TestTitleIdIso() {
    // XDVDFS image, partition at 0: volume descriptor at sector 32, root table at 34
    // (a folder, then DEFAULT.XEX), the executable at sector 36.
    const uint32_t S = 2048;
    std::vector<uint8_t> iso(38 * S, 0);
    memcpy(&iso[32 * S], "MICROSOFT*XBOX*MEDIA", 20);
    PutLe32(&iso[32 * S + 20], 34);
    PutLe32(&iso[32 * S + 24], S);
    memset(&iso[34 * S], 0xFF, S);
    uint8_t* e = &iso[34 * S];
    const char* dir = "media";
    memset(e, 0, 14); PutLe32(e + 4, 37); PutLe32(e + 8, S); e[12] = 0x10; e[13] = 5; memcpy(e + 14, dir, 5);
    e += (14 + 5 + 3) & ~3;
    memset(e, 0, 14); PutLe32(e + 4, 36); PutLe32(e + 8, 0x200); e[12] = 0x20; e[13] = 11; memcpy(e + 14, "DEFAULT.XEX", 11);
    const std::vector<uint8_t> xex = FakeXex(0x425307D3);
    memcpy(&iso[36 * S], xex.data(), xex.size());
    const std::string isoPath = TempPath("x360remap_test_game.iso");
    WriteBytes(isoPath, iso);
    CHECK(TitleIdFromFile(isoPath) == 0x425307D3);

    const std::string xexPath = TempPath("x360remap_test_default.xex");
    WriteBytes(xexPath, FakeXex(0x54510842));
    CHECK(TitleIdFromFile(xexPath) == 0x54510842);

    const std::string zeros = TempPath("x360remap_test_zeros.iso");
    WriteBytes(zeros, std::vector<uint8_t>(40 * S, 0));
    CHECK(TitleIdFromFile(zeros) == 0);                                 // no XDVDFS magic
    CHECK(TitleIdFromFile(TempPath("x360remap_no_such_file.iso")) == 0);
    CHECK(TitleIdFromFile("Q:\\removed drive\\game.iso") == 0);

    // LoadXeniaGames: recent.toml next to the exe, Title IDs filled (0 when unreadable).
    const std::string dirPath = TempPath("x360remap_test_xenia\\");
    CreateDirectoryA(dirPath.c_str(), nullptr);
    {
        std::ofstream r(dirPath + "recent.toml", std::ios::binary);
        r << "[0]\npath = '" << xexPath << "'\ntitle_name = 'Metro 2033'\n\n[1]\npath = 'Q:\\gone.iso'\ntitle_name = 'Gone'\n";
    }
    const std::vector<XeniaGame> games = LoadXeniaGames(dirPath + "xenia_canary.exe");
    CHECK(games.size() == 2);
    if (games.size() == 2) CHECK(games[0].titleId == 0x54510842 && games[1].titleId == 0);
    DeleteFileA(isoPath.c_str()); DeleteFileA(xexPath.c_str()); DeleteFileA(zeros.c_str());
}

static void TestXeniaKind() {
    CHECK(XeniaKindOf("C:\\x\\xenia_canary.exe") == XENIA_CANARY);
    CHECK(XeniaKindOf("C:\\x\\XENIA_CANARY.EXE") == XENIA_CANARY);
    CHECK(XeniaKindOf("D:\\y\\xenia_canary_mousehook.exe") == XENIA_MOUSEHOOK);
    CHECK(XeniaKindOf("xenia.exe") == XENIA_CANARY);
    CHECK(XeniaKindOf("C:\\Windows\\notepad.exe") == XENIA_UNKNOWN);
    CHECK(XeniaKindOf("") == XENIA_UNKNOWN);
}

static void TestXeniaCommandLine() {
    CHECK(XeniaCommandLine(L"C:\\Jeux\\X\u00e9nia\\xenia_canary.exe", L"D:\\Jeux\\M\u00e9tro 2033\\Default.xex") ==
          L"\"C:\\Jeux\\X\u00e9nia\\xenia_canary.exe\" --hid=xinput \"D:\\Jeux\\M\u00e9tro 2033\\Default.xex\"");
    CHECK(XeniaCommandLine(L"C:\\x\\xenia_canary.exe", L"") == L"\"C:\\x\\xenia_canary.exe\" --hid=xinput");
    CHECK(XeniaWide("D:\\M\xC3\xA9tro") == L"D:\\M\u00e9tro");                 // UTF-8 -> UTF-16
}

// ---------------------------------------------------------------------------
// X360Remap pad next to Xenia (xenia_pad_win.cpp)
static std::string ReadBytes(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

static void TestPadClassify() {
    const std::string ours = "MZ\x90 X360Remap pad loaded by %s v2";
    CHECK(PadClassify("", ours) == PAD_NONE);
    CHECK(PadClassify(ours, ours) == PAD_CURRENT);
    CHECK(PadClassify("MZ\x90 X360Remap pad loaded by %s v1", ours) == PAD_OLD);
    CHECK(PadClassify("MZ\x90 x360ce", ours) == PAD_FOREIGN);
}

// The spec: "installe la manette si besoin (demande la première fois)" (review 2026-11-23).
static void TestPadNeedsConsent() {
    CHECK(PadNeedsConsent(PAD_NONE));
    CHECK(PadNeedsConsent(PAD_FOREIGN));      // another tool's DLL is moved aside: ask
    CHECK(!PadNeedsConsent(PAD_OLD));         // our own, older: updated silently
    CHECK(!PadNeedsConsent(PAD_CURRENT));
}

static void TestPadInstall() {
    const std::string dir = TempPath("x360remap_test_pad\\");
    CreateDirectoryA(dir.c_str(), nullptr);
    const std::string dll = dir + "xinput1_4.dll", backup = dll + ".before_x360remap";
    DeleteFileA(dll.c_str()); DeleteFileA(backup.c_str()); DeleteFileA((backup + ".2").c_str());
    std::string err;
    CHECK(PadInstallBytes(dir, "MZ X360Remap pad v1", err));                 // nothing there: written
    CHECK(ReadBytes(dll) == "MZ X360Remap pad v1" && GetFileAttributesA(backup.c_str()) == INVALID_FILE_ATTRIBUTES);
    WriteBytes(dll, std::vector<uint8_t>{ 'M', 'Z', ' ', 'x', '3', '6', '0', 'c', 'e' });
    CHECK(PadInstallBytes(dir, "MZ X360Remap pad v2", err));                 // a foreign file is kept
    CHECK(ReadBytes(dll) == "MZ X360Remap pad v2" && ReadBytes(backup) == "MZ x360ce");
    CHECK(PadInstallBytes(dir, "MZ X360Remap pad v3", err));                 // ours, older: replaced, backup untouched
    CHECK(ReadBytes(dll) == "MZ X360Remap pad v3" && ReadBytes(backup) == "MZ x360ce");
    WriteBytes(dll, std::vector<uint8_t>{ 'M', 'Z', ' ', 'o', 't', 'h', 'e', 'r' });
    CHECK(PadInstallBytes(dir.substr(0, dir.size() - 1), "MZ X360Remap pad v3", err));   // no final backslash
    CHECK(ReadBytes(backup) == "MZ x360ce" && ReadBytes(backup + ".2") == "MZ other");  // first backup never overwritten
    CHECK(!PadInstallBytes(TempPath("x360remap_no_such_dir\\"), "MZ X360Remap pad v3", err) && !err.empty());
    CHECK(!PadLoadedIn(GetCurrentProcessId(), dir));
}

// Waiting for the game after "Play in Xenia" (xenia_play_win.cpp polls every 500 ms).
static void TestPlayWaitDecision() {
    CHECK(PlayDecideWait(false, 0, 0x54510842, 1000, 120000) == PLAYWAIT_MORE);
    CHECK(PlayDecideWait(true, 0, 0x54510842, 1000, 120000) == PLAYWAIT_MORE);              // Xenia up, no game yet
    CHECK(PlayDecideWait(true, 0x54510842, 0x54510842, 9000, 120000) == PLAYWAIT_READY);
    CHECK(PlayDecideWait(true, 0x415608CB, 0x54510842, 9000, 120000) == PLAYWAIT_OTHER_GAME);
    CHECK(PlayDecideWait(true, 0x415608CB, 0, 9000, 120000) == PLAYWAIT_READY);             // Title ID unknown: the running game
    CHECK(PlayDecideWait(false, 0, 0x54510842, 120000, 120000) == PLAYWAIT_TIMEOUT);
    CHECK(PlayDecideWait(true, 0x54510842, 0x54510842, 130000, 120000) == PLAYWAIT_READY);  // ready wins over the clock
}

// Start of the Studio: "where do you want to play?" (studio_flow_win.cpp).
static void TestStudioFlow() {
    CHECK(!StudioAskPcDevices(2, true, 3));    // Xenia only: never the console devices question
    CHECK(!StudioAskPcDevices(1, false, 3));   // console path, console not connected yet
    CHECK(!StudioAskPcDevices(1, true, 0));    // nothing to ask
    CHECK(StudioAskPcDevices(1, true, 2));
    CHECK(StudioAskPcDevices(3, true, 1));
    CHECK(!StudioAskPcDevices(0, true, 2));    // not chosen yet: the welcome comes first
    CHECK(StudioStartTab(1) == 0 && StudioStartTab(2) == 5 && StudioStartTab(3) == 0 && StudioStartTab(0) == 0);
    CHECK(StudioShowWelcome(0) && !StudioShowWelcome(1) && !StudioShowWelcome(2) && !StudioShowWelcome(3));
    // Keyboards / mice of this PC on the Keyboard & mouse page (answer: 1 same as console, 0 no, -1 not asked).
    CHECK(StudioListPcDevice(1, 1) && !StudioListPcDevice(1, 0) && !StudioListPcDevice(1, -1));
    CHECK(StudioListPcDevice(2, -1) && StudioListPcDevice(3, 0) && StudioListPcDevice(2, 1));   // Xenia plays with this PC's devices
    CHECK(!StudioListPcDevice(0, -1));
    // The console install wizard opens on its own only on a console path without an address.
    CHECK(StudioAutoWizard(1, true) && StudioAutoWizard(3, true));
    CHECK(!StudioAutoWizard(2, true) && !StudioAutoWizard(0, true) && !StudioAutoWizard(1, false));
    // Sharing camera lines: asked once, after the welcome page, never in test runs.
    CHECK(StudioAskShare(0, false, false));
    CHECK(!StudioAskShare(1, false, false) && !StudioAskShare(2, false, false));
    CHECK(!StudioAskShare(0, true, false) && !StudioAskShare(0, false, true));
}

// The user's profile for the X360Remap pad next to Xenia (pad_profile_win.cpp).
static void TestScanFromHidUsage() {
    uint16_t scan = 0; bool ext = true;
    CHECK(ScanFromHidUsage(0x1A, &scan, &ext) && scan == 0x11 && !ext);   // W position
    CHECK(ScanFromHidUsage(0x52, &scan, &ext) && scan == 0x48 && ext);    // up arrow
    CHECK(!ScanFromHidUsage(0x00, &scan, &ext));
}

static void TestBuildPadProfile() {
    CHECK(LoadMappingsFromJson("[]"));
    CHECK(SetProfileKeyOverride(0x1532, 0x022B, 0x41560817, 0x1E, KEYACT_X));                 // key "1" -> X in MW2
    CHECK(SetProfileButtonOverride(0x1E7D, 0x2E22, 0x41560817, 1, &ButtonsReport::y_button));   // right button -> Y in MW2
    const std::string t = BuildPadProfile(FindMapping(0x1532, 0x022B), FindMapping(0x1E7D, 0x2E22));
    CHECK(t.compare(0, 16, "x360remap-pad 1\n") == 0 || t.compare(0, 17, "x360remap-pad 1\r\n") == 0);
    CHECK(t.find("[default]") != std::string::npos);
    CHECK(t.find("key 11 0 LSTICK_UP") != std::string::npos);       // default layout: W
    CHECK(t.find("mouse 0 RT") != std::string::npos && t.find("mouse 1 LT") != std::string::npos);
    const size_t title = t.find("[title 41560817]");
    CHECK(title != std::string::npos);
    CHECK(t.find("key 2 0 X", title) != std::string::npos);        // the override, in the game's section
    CHECK(t.find("mouse 1 Y", title) != std::string::npos);
    CHECK(t.find("key 1C 0 A") != std::string::npos);               // Enter = A, as the plugin always adds
    // Plugin indices: 3 / 4 wheel (not readable by the pad), 5 / 6 side buttons -> pad 3 / 4 (review 2026-11-24).
    CHECK(SetProfileButtonOverride(0x1E7D, 0x2E22, 0x54510842, 5, &ButtonsReport::x_button));
    CHECK(SetProfileButtonOverride(0x1E7D, 0x2E22, 0x54510842, 3, &ButtonsReport::b_button));
    const std::string w = BuildPadProfile(FindMapping(0x1532, 0x022B), FindMapping(0x1E7D, 0x2E22));
    const size_t metro = w.find("[title 54510842]");
    CHECK(metro != std::string::npos && w.find("mouse 3 X", metro) != std::string::npos);
    CHECK(w.find("mouse 3 B") == std::string::npos);
    const std::string none = BuildPadProfile(nullptr, nullptr);       // no device chosen: the default layout
    CHECK(none.find("key 11 0 LSTICK_UP") != std::string::npos && none.find("[title") == std::string::npos);
    CHECK(LoadMappingsFromJson("[]"));
}

int main(int argc, char** argv) {
    TestKeyTable();
    TestScanFromHidUsage();
    TestBuildPadProfile();
    TestStudioFlow();
    TestPlayWaitDecision();
    TestPadClassify();
    TestPadNeedsConsent();
    TestPadInstall();
    TestRecentToml();
    TestTitleIdXex();
    TestStfsGame();
    TestMouseToStick();
    TestScanGameFolder();
    TestCoverFrontUrl();
    TestXeniaFps();
    TestTitleIdIso();
    TestXeniaKind();
    TestXeniaCommandLine();
    TestPickMovedConsole();
    TestSettingsRoundTrip();
    TestRemoteGuards();
    TestLaunchIniFix();
    TestPadEntryFromPc();
    CHECK(CheckStringTableIntegrity() == -1);   // every translation at its own id (2026-12-12: a swap showed the wrong text)
    TestReleaseParse();
    TestSharedLineKeyIgnoresName();
    TestParseSharedAnswer();
    TestParseSharedAnswerGarbage();
    TestSharedPostBody();
    TestInstallSkipsExistingBuild();
    TestXeniaFindsFromLog();
    TestMigrateXeniaFinds();
    TestMigrateXeniaFindsIdempotent();
    TestSharedStateRoundTrip();
    TestSharedStateNoResend();
    TestSharedCacheRoundTrip();
    TestSharedRowFor();
    TestSharedOwnLinesSkipsXenia();
    TestSharedKept();
    TestExtractZip();
    {   // device paths Windows gives for USB and Bluetooth HID devices
        uint16_t v = 0, p = 0;
        CHECK(plat::ParseVidPid("\\?\\HID#VID_046D&PID_C52B&MI_00#7&2c2b&0&0000#{884b96c3}", v, p) && v == 0x046D && p == 0xC52B);
        CHECK(plat::ParseVidPid("\\?\\hid#vid_1532&pid_022b&mi_01#8&1&0&0000#{378de44c}", v, p) && v == 0x1532 && p == 0x022B);
        CHECK(plat::ParseVidPid("\\?\\HID#{00001124-0000-1000-8000-00805f9b34fb}_VID&0002046d_PID&b023&Col01#9&1#{4d1e55b2}", v, p) && v == 0x046D && p == 0xB023);
        CHECK(!plat::ParseVidPid("\\?\\ACPI#PNP0303#4&1d401fb5&0#{884b96c3}", v, p));
    }
    // test_windows.exe github: the real GitHub, read only (not run by run_tests.ps1)
    if (argc >= 2 && strcmp(argv[1], "github") == 0) {
        for (int previews = 1; previews >= 0; previews--) {
            ReleaseInfo r;
            std::string err, zip;
            const bool ok = FetchNewestRelease(previews != 0, r, err);
            CHECK(ok);
            printf("  previews=%d: %s id=%lld zip=%s %s\n", previews, r.name.c_str(), r.id, r.zipUrl.c_str(), err.c_str());
            if (ok && !r.zipUrl.empty()) {
                CHECK(HttpGet(r.zipUrl, zip, err) && zip.size() > 1000 && zip.compare(0, 2, "PK") == 0);
                printf("  zip downloaded: %u bytes %s\n", (unsigned)zip.size(), err.c_str());
            }
        }
    }
    TestHudLayout();
    TestStatusDevices();
    if (argc >= 3 && strcmp(argv[1], "ftp") == 0) {
        TestFtp(atoi(argv[2]));
        // fake xbdm on port + 1000 (run_tests.ps1): the reboot request
        std::string err;
        CHECK(XbdmColdReboot("127.0.0.1", err, atoi(argv[2]) + 1000));
        CHECK(!XbdmColdReboot("127.0.0.1", err, 1));   // nothing listening there
        TestLiveWatch(atoi(argv[2]) + 1000);
    }
    if (argc >= 3 && strcmp(argv[1], "ftpcut") == 0) TestFtpCut(atoi(argv[2]));
    if (argc >= 3 && strcmp(argv[1], "watchdeath") == 0) TestWatchDeath(atoi(argv[2]) + 1000, false);
    if (argc >= 3 && strcmp(argv[1], "watchreboot") == 0) TestWatchDeath(atoi(argv[2]) + 1000, true);
    printf("%d checks passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
