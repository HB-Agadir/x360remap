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
// STFS package header (LIVE / PIRS / CON): a Games on Demand (content type 0x7000) or an Xbox Live
// Arcade game (0xD0000). Title ID at 0x360, display name UTF-16BE at 0x411. False for anything else.
bool StfsGameInfo(const uint8_t* data, size_t size, uint32_t* titleId, std::string* name);
// A .xex, the default.xex of an XDVDFS image (.iso), or a GOD / XBLA package header. 0 on any failure.
uint32_t TitleIdFromFile(const std::string& path);

enum XeniaKind { XENIA_UNKNOWN, XENIA_CANARY, XENIA_MOUSEHOOK };
XeniaKind XeniaKindOf(const std::string& exePath);      // by the file name

// "exe" --hid=xinput "game": the pad is read through xinput1_4.dll, never SDL (a real
// pad would take player 1) nor Xenia's keyboard mode. game may be empty.
std::wstring XeniaCommandLine(const std::wstring& exe, const std::wstring& game);
std::wstring XeniaWide(const std::string& utf8);

// recent.toml next to the exe (portable Xenia), else Documents\Xenia; Title IDs filled.
std::vector<XeniaGame> LoadXeniaGames(const std::string& exePath);

// Games page (2026-12-09): the game files in a folder and eight levels of subfolders: .iso, .xex
// (an extracted game is its default.xex, nothing else in its folder), Games on Demand and Xbox Live Arcade packages (a file
// without extension in <Title ID>/00007000 or 000D0000). Title ID read from the file; the name from
// the package, else from the path.
std::string GameNameFromPath(const std::string& path);
std::vector<XeniaGame> ScanGameFolder(const std::string& dir);   // ListGameFiles + ReadGameEntry
// The two halves, so a scan can show its progress: the candidate files (no file read), then
// each one read. ReadGameEntry is false for a package that is not a game (saved game, DLC).
std::vector<std::string> ListGameFiles(const std::string& dir);
bool ReadGameEntry(const std::string& path, XeniaGame* out);

// One look at Xenia while "Play in Xenia" waits for the game (xenia_play_win.cpp).
// attached: the game runs and its executable was read; runningTitle from the window
// title (0 if none yet). wanted 0 = Title ID unknown: whatever game runs is taken.
enum PlayWait { PLAYWAIT_MORE, PLAYWAIT_READY, PLAYWAIT_OTHER_GAME, PLAYWAIT_TIMEOUT };
PlayWait PlayDecideWait(bool attached, uint32_t runningTitle, uint32_t wanted, int elapsedMs, int limitMs);

// A game runs when Xenia's window title shows "| [<Title ID>" (EmulatorWindow::UpdateTitle). Some builds
// add " | 59.94 FPS" (canary_experimental 2026-12), HB's of 2026-09-22 does not: fps = -1 then.
bool XeniaGameInTitle(const std::string& title, float* fps);
