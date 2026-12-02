#pragma once
// Original Xbox 360 controllers (2026-11-28, docs/superpowers/specs/
// 2026-11-28-all-controllers-step1-design.md): turns one raw controller read
// plus its mapping (device 0000:360N in X360Remap.json) into what the game
// gets. Pure memory work, no SDK header, no I/O: called from
// XInputdReadStateHook and tested on PC (tests/test_xbox_pad.cpp).
#include <stdint.h>
#include "mapping.h"

// Same bit values as XINPUT_GAMEPAD.wButtons (0x0400 = Guide, when the read reports it).
struct XPad { uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; };

enum { XPAD_SAFETY_MS = 3000, XPAD_SILENCE_MS = 500 };
// Safety exit combos, held XPAD_SAFETY_MS: Guide + BACK, or BACK + START + LB
// (research R2: Guide may not reach the hooked read).
enum { XPAD_COMBO_GUIDE_BACK = 0x0400 | 0x0020, XPAD_COMBO_FALLBACK = 0x0020 | 0x0010 | 0x0100 };

// One per player slot; zero-init = idle.
struct XPadSlotState {
    MacroPlay play[MAX_MACROS];
    uint32_t safetyStart;
    bool suspended;      // safety exit done: left alone until reboot
    uint32_t lastSeen;
    bool notifySuspend;  // the polling thread sends the notification and clears it
    // Added by the builder: "lastSeen is valid", the held-combo flag, and the
    // macro list the plays belong to (a reload or another game restarts them).
    bool seen, safetyHeld;
    const HidButtonMacro* macrosSeen;
};

// Held cells in kPadFieldNames order (A B X Y LB RB LT RT L3 R3 START BACK GUIDE
// DU DD DL DR); a trigger counts at >= 60 (REAL_TRIGGER_PRESS_THRESHOLD).
uint32_t XPadCells(const XPad& p);
// Cells <-> macro masks (bit i = kButtonFieldNames[i], see MacroFieldBit).
uint32_t PadCellsToMacroMask(uint32_t cells);
uint32_t MacroMaskToPadCells(uint32_t mask);

// Returns true once, when a safety combo has been held XPAD_SAFETY_MS: sets
// suspended and notifySuspend. Reads the raw input, so a remap never hides it.
bool XPadSafetyTick(XPadSlotState& s, const XPad& raw, uint32_t now);

// Packet number for the game: raw + bump, never below the last one given for this
// controller (*last is per device context; the bump of its slot may change when learned).
uint32_t XPadPacket(uint32_t raw, uint32_t bump, uint32_t* last);

// Only when inGame (dashboard, Aurora and the guide keep the original buttons):
// button remap (cell -> mapped field, unmapped cells keep their meaning), macros
// and turbo (their trigger cells are not remapped; the first macro of a cell wins). A mapped trigger output is 255 or
// 0, an unmapped trigger keeps its analog value. Sticks untouched.
void XPadApply(const HidDeviceMapping* map, uint32_t titleId, bool inGame,
               XPadSlotState& s, uint32_t now, XPad* io);
