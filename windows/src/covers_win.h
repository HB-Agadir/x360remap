#pragma once
// Game covers for the PC games (2026-12-11), NetISO Manager's cover code brought into the Studio:
// a front cover from XboxUnity (the site Aurora uses) downloaded in the background, or one the user
// picks among XboxUnity's or from a picture on the PC. Kept as cache\covers\<TITLEID>.png, which
// wins over the console's Aurora cover.
#include <stdint.h>
#include <string>
#include <vector>

// The cover kept for this game on this PC (a downloaded or chosen picture). False when none.
bool CoverPicturePath(uint32_t titleId, std::string* path);
// The official cover, in the background, once per game and per run (nothing when one is kept).
void CoverDownload(uint32_t titleId);
// "Use XboxUnity's cover again": the official cover replaces the kept one.
void CoverDownloadAgain(uint32_t titleId);
// "Choose a cover...": a PNG / JPEG / BMP from the PC. False when it is not a picture.
bool CoverFromFile(uint32_t titleId, const std::string& path);
// A game whose kept cover changed since the last call (draw it again). False when none.
bool CoverTakeChanged(uint32_t* titleId);

// "Import from XboxUnity...": the covers the site holds for a game (12 at most), as they arrive.
void CoverChoicesStart(uint32_t titleId);
struct CoverChoicesState {
    uint32_t titleId = 0;
    bool done = false;    // every picture has arrived (or the site could not be reached)
    size_t count = 0;     // pictures arrived so far, in the site's order (official first)
};
CoverChoicesState CoverChoicesNow();
bool CoverChoicePicture(size_t index, std::string* bytes);   // a picture's file bytes
bool CoverFromChoice(uint32_t titleId, size_t index);
