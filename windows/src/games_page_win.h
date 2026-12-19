#pragma once
// Games page of the Windows Studio (2026-12-09): Game profiles and Direct aim merged, drawn
// after _design_refs/games_page_mockup, reworked the same day after HB's test (design critique):
// one view, a carousel of the games (console library and this PC's Xenia games) and, under the
// centre game, what is used: Play in Xenia, this game's sensitivity, direct aim (Find the camera)
// and More settings. No keys here: they belong to the Keyboard & mouse page.
// model_win.cpp gives the data and handles the requests.
#include <stdint.h>
#include <string>
#include <vector>

struct GamesTile {
    uint32_t    tid = 0;
    std::string name;
    void*       tex = nullptr;   // cover texture, null = title card
    int         w = 0, h = 0;
    bool        onConsole = false, hasProfile = false;
    std::string pcPath;          // empty = not on this PC
    int         camStatus = 0;   // AimGameInfo::status
    int         libIndex = -1;   // index in the profile library, -1 = no profile possible (Title ID unknown)
};

struct GamesPageState {
    int   focus = 0;        // tile in front
    bool  settings = false; // the game's page (Aurora style): 3D cover, its information, the profile panel on the right
    float detailT = 0.0f;   // its opening animation, 0..1
    bool  folders = false;  // "Game folders": the list of scanned folders replaces the carousel
    int   foldersScroll = 0; // its first folder shown
    int   filter = -1;      // 0 all, 1 console, 2 PC; -1 = not set yet (model_win picks it from "where to play")
    float pos = 0.0f;       // animated focus
    bool  moved = false;    // the user has browsed once (the navigation hint goes away)
    int   counts[3] = { 0, 0, 0 };   // games in all, on the console, on this PC (shown on the filter)
    int   firstShown = 0, lastShown = -1;   // tiles drawn this frame (covers load for these)
    // Covers (2026-12-11, NetISO Manager's game menu): right click on a game.
    uint32_t coverTid = 0;        // the game the menu or the picker is for
    bool  coverPicker = false;    // "Import from XboxUnity...": the site's covers over the carousel
    int   coverPick = -1;         // the picture clicked in the picker
    struct Choice { void* tex = nullptr; int w = 0, h = 0; };
    std::vector<Choice> choices;  // filled by model_win as they arrive
    bool  choicesDone = false;
};

// The centre game's profile: its sensitivity is edited right under the carousel.
struct GamesProfileView {
    bool ownProfile = false;
    int* sensitivity = nullptr;   // 1000..30000, the profile editor's value
    int* gimxMode = nullptr;      // GIMX_MODE_* of the edited profile (mapping.h)
    float* gimxMultX = nullptr;   // GIMX speed H and V
    float* gimxMultY = nullptr;
};

enum GamesRequest { GR_NONE, GR_SAVE_PROFILE, GR_MORE_SETTINGS, GR_COVER_UNITY, GR_COVER_FILE, GR_COVER_RESET, GR_COVER_PICK, GR_REFRESH };

// tiles: already filtered. Draws over the header the shared page drew; returns a GamesRequest.
int DrawGamesCarousel(const std::vector<GamesTile>& tiles, GamesPageState& st, const GamesProfileView& pv, float canvasW);
