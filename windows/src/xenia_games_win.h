#pragma once
// Xenia's own files, for the Direct aim page (stage 2, 2026-11-23): the games Xenia
// ran last (recent.toml), the Title ID of a game file (.xex, or default.xex inside an
// Xbox 360 .iso) and the command line that starts Xenia with the X360Remap pad.
#include <stdint.h>
#include <string>
#include <vector>

struct XeniaGame {
    std::string path, name;      // UTF-8
    long long lastRun = 0;
    uint32_t titleId = 0;        // 0 = unknown (file missing or not readable)
};

// recent.toml as Xenia writes it: [0], [1]... with path, title_name, last_run_time.
// Entries without a path are skipped; file order is kept (Xenia writes newest first).
std::vector<XeniaGame> ParseRecentToml(const std::string& text);

// XEX2 header: Title ID of the execution info (optional header 0x00040006, +0x0C).
// 0 when the data is not XEX2 or any offset falls outside it.
uint32_t TitleIdFromXex(const uint8_t* data, size_t size);
// A .xex, or the default.xex of an XDVDFS image (.iso). 0 on any failure.
uint32_t TitleIdFromFile(const std::string& path);

enum XeniaKind { XENIA_UNKNOWN, XENIA_CANARY, XENIA_MOUSEHOOK };
XeniaKind XeniaKindOf(const std::string& exePath);      // by the file name

// "exe" --hid=xinput "game": the pad is read through xinput1_4.dll, never SDL (a real
// pad would take player 1) nor Xenia's keyboard mode. game may be empty.
std::wstring XeniaCommandLine(const std::wstring& exe, const std::wstring& game);
std::wstring XeniaWide(const std::string& utf8);

// recent.toml next to the exe (portable Xenia), else Documents\Xenia; Title IDs filled.
std::vector<XeniaGame> LoadXeniaGames(const std::string& exePath);

// One look at Xenia while "Play in Xenia" waits for the game (xenia_play_win.cpp).
// attached: the game runs and its executable was read; runningTitle from the window
// title (0 if none yet). wanted 0 = Title ID unknown: whatever game runs is taken.
enum PlayWait { PLAYWAIT_MORE, PLAYWAIT_READY, PLAYWAIT_OTHER_GAME, PLAYWAIT_TIMEOUT };
PlayWait PlayDecideWait(bool attached, uint32_t runningTitle, uint32_t wanted, int elapsedMs, int limitMs);
