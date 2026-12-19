#pragma once
// Mouse to right stick on the PC (2026-12-09): a game started from the Studio with no camera known
// plays with the mouse as the right stick, with the game profile's method, Classic or GIMX. Same
// chain as the console plugin (X360Remap/main.cpp, XInputdReadStateHook): smoothing, sensitivity
// / 8, overflow carry, curve, dead zone, anti-dead zone; or GimxMouseToStick.
#include <stdint.h>
#include "../../X360Remap/mapping.h"

struct MouseStickState {
    GimxState      gimx;
    SmoothingState smooth;
    int32_t        carryX, carryY;   // stick past the edge, given back on the next reads
    uint32_t       lastMs;           // 0 = first call
};
void MouseStickReset(MouseStickState* s);
// dx, dy: raw mouse counts since the last call (dy > 0 = mouse moved down). Writes -32768..32767.
// Meant to be called ~60 times a second, the console's rate (its Classic scale is tuned for it).
void MouseToStick(const EffectiveMouseSettings& e, MouseStickState* s, int32_t dx, int32_t dy, uint32_t nowMs,
                  int32_t* stickX, int32_t* stickY);
