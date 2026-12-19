#pragma once
// PC in-game display (HB 2026-12-11): what the In-game display page sets is drawn over Xenia
// on this PC, in transparent click-through windows. No console, nothing to send.
//  - the keyboard / mouse or controller drawing (the plugin's drawing code, overlay_preview.cpp);
//  - PC stats read from Windows: Xenia's FPS (its window title), CPU, GPU, memory, clock.
// F8 in Xenia shows or hides it. Settings: pc_overlay_settings.txt in the data folder, the same
// format as the console's overlay_settings.txt; stats_items holds the PC_ST_* bits below.
#include <mutex>
#include <string>
#include "../../application/overlay_settings.h"

enum { PC_ST_FPS = 1, PC_ST_CPU = 2, PC_ST_GPU = 4, PC_ST_RAM = 8, PC_ST_CLOCK = 16, PC_ST_COUNT = 5 };

struct PcStats {
    bool  xenia = false;            // a Xenia window with a game is found
    float fps = 0.0f;               // from its title, valid when xenia
    float cpu = -1.0f, gpu = -1.0f; // percent, -1 = not known yet
    float ramUsedGb = 0.0f, ramTotalGb = 0.0f;
};

std::string PcOverlaySettingsPath();
void PcOverlayDefaults(OverlaySettings& s);      // keyboard drawing bottom left, FPS CPU GPU RAM top right
void PcOverlayLoad(OverlaySettings& s);          // the PC defaults when there is no file yet
void PcOverlayStart();                           // once, at start: the overlay thread
PcStats PcOverlayStats();                        // the last sample (every half second)
std::mutex& PcOverlayRenderLock();               // overlay_preview.cpp keeps its state in globals
// The stats line as drawn in the game ("FPS 59.9", "CPU 23 %"...), item i of PC_ST_*; false if off.
bool PcStatText(const OverlaySettings& s, const PcStats& st, int i, std::string& label, std::string& value);

// The PC keyboard drawing (HB 2026-12-16: the console one is too wide for a PC screen): only the
// keys a game uses, packed, and the mouse. Same contract as OverlayPreviewRenderLive: clears the
// 1280x720 canvas, draws at keysX / keysY (kept inside the canvas) and returns the block.
#include <vector>
#include <cstdint>
// The keys the profile in play assigns (HID usages), from the UI thread each frame:
// the keyboard drawing shows these, not a fixed set (HB 2026-12-16).
void PcOverlaySetKeys(const std::vector<uint8_t>& hids);
struct OverlayLiveInput;
void PcKeysRender(const OverlaySettings& s, const OverlayLiveInput* live, uint8_t* base, int pitch,
                  uint32_t (*pack)(unsigned r, unsigned g, unsigned b, unsigned a),
                  int* blockX, int* blockY, int* blockW, int* blockH);
