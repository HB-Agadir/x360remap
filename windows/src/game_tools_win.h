#pragma once
// Per-game tools of the Game profiles page that only exist on the PC:
// direct-aim camera lines (camera_addresses.txt of the working copy) and
// export / import of one game's profile as a small .json file.
#include <stdint.h>
#include <string>
#include <vector>
#include "model_win.h"
#include "shared_lines_win.h"

struct GameCameraInfo {
    std::vector<std::string> learned;   // lines of camera_addresses.txt for this game (console)
    std::vector<std::string> xenia;     // lines of xenia_camera_lines.txt for this game (this PC's Xenia)
    std::vector<std::string> builtin;   // lines built into the plugin (camera_known.cpp)
};
void GameCameras(uint32_t titleId, GameCameraInfo& out);

// Adds the camera lines found in text (pasted from Xenia Camera Finder, one or
// more lines, comments ignored). Every line is checked with CamParseLine; if
// one is invalid nothing is written and err names it. onlyTitleId != 0 refuses
// lines of another game. A line for the same game and build replaces the old
// one. `where` picks the file: console lines (camera_addresses.txt, sent to the
// console) or Xenia lines (xenia_camera_lines.txt, this PC only). Returns the
// number of lines written.
int ImportCameraLines(const std::string& text, uint32_t onlyTitleId, std::string& err, SharedPlatform where = SHARED_CONSOLE);

// Imports this game's lines that Xenia Camera Finder saved in
// %LOCALAPPDATA%\X360Remap\found_cameras.txt (same rules as ImportCameraLines).
// Returns how many, 0 if it has none for this game.
int ImportFoundCameras(uint32_t titleId, std::string& err);

// Once at start: lines the Studio's Camera Finder found (its log) leave camera_addresses.txt
// for xenia_camera_lines.txt. Returns how many moved.
int MigrateXeniaLines();
// Changes when either camera file changes.
uint64_t CameraFilesStamp();

// Removes this game's lines from both camera files. Returns how many.
int RemoveGameCameras(uint32_t titleId);

// One game's mouse profile (+ its learned camera lines) for sharing.
bool ExportGameProfile(const ModelDevice& mouse, uint32_t titleId, const std::string& gameName, const std::string& path);
bool ImportGameProfile(const ModelDevice& mouse, const std::string& path, uint32_t& titleIdOut, std::string& err);
