#include "xbox_pad.h"
#include <string.h>

enum { XPAD_CELLS = 17, XPAD_LT = 6, XPAD_RT = 7, XPAD_TRIGGER_PRESS = 60 };
// Macro bits of the two triggers (kButtonFieldNames: l2 = 6, r2 = 7).
enum { MB_L2 = 1u << 6, MB_R2 = 1u << 7 };

// Per cell (kPadFieldNames order): its wButtons bit (0 for the triggers) and its macro bit index.
static const uint16_t kCellXInput[XPAD_CELLS] = {
    0x1000, 0x2000, 0x4000, 0x8000, 0x0100, 0x0200, 0, 0,
    0x0040, 0x0080, 0x0010, 0x0020, 0x0400, 0x0001, 0x0002, 0x0004, 0x0008 };
static const uint8_t kCellMacroBit[XPAD_CELLS] = { 0, 1, 2, 3, 4, 5, 6, 7, 10, 11, 9, 8, 12, 15, 16, 13, 14 };

uint32_t XPadCells(const XPad& p) {
    uint32_t c = 0;
    for (int i = 0; i < XPAD_CELLS; i++)
        if (kCellXInput[i] && (p.buttons & kCellXInput[i])) c |= 1u << i;
    if (p.lt >= XPAD_TRIGGER_PRESS) c |= 1u << XPAD_LT;
    if (p.rt >= XPAD_TRIGGER_PRESS) c |= 1u << XPAD_RT;
    return c;
}

uint32_t PadCellsToMacroMask(uint32_t cells) {
    uint32_t m = 0;
    for (int i = 0; i < XPAD_CELLS; i++)
        if (cells & (1u << i)) m |= 1u << kCellMacroBit[i];
    return m;
}

uint32_t MacroMaskToPadCells(uint32_t mask) {
    uint32_t c = 0;
    for (int i = 0; i < XPAD_CELLS; i++)
        if (mask & (1u << kCellMacroBit[i])) c |= 1u << i;
    return c;
}

// A read after a silence (controller off, unplugged, not polled) starts from idle.
static void Touch(XPadSlotState& s, uint32_t now) {
    if (s.seen && now - s.lastSeen > XPAD_SILENCE_MS) {
        memset(s.play, 0, sizeof(s.play));
        s.safetyHeld = false;
        s.safetyStart = 0;
    }
    s.seen = true;
    s.lastSeen = now;
}

bool XPadSafetyTick(XPadSlotState& s, const XPad& raw, uint32_t now) {
    Touch(s, now);
    if (s.suspended) return false;
    const bool held = (raw.buttons & XPAD_COMBO_GUIDE_BACK) == XPAD_COMBO_GUIDE_BACK ||
                      (raw.buttons & XPAD_COMBO_FALLBACK) == XPAD_COMBO_FALLBACK;
    if (!held) { s.safetyHeld = false; return false; }
    if (!s.safetyHeld) { s.safetyHeld = true; s.safetyStart = now; return false; }
    if (now - s.safetyStart < XPAD_SAFETY_MS) return false;
    s.suspended = true;
    s.notifySuspend = true;
    return true;
}

void XPadApply(const HidDeviceMapping* map, uint32_t titleId, bool inGame,
               XPadSlotState& s, uint32_t now, XPad* io) {
    Touch(s, now);
    uint8_t macroCount = 0;
    const HidButtonMacro* macros = inGame ? ResolveEffectiveMacros(map, titleId, &macroCount) : 0;
    if (macros != s.macrosSeen) {   // reload, other game, dashboard: no play carries over
        memset(s.play, 0, sizeof(s.play));
        s.macrosSeen = macros;
    }
    if (s.suspended || !map || !inGame) return;   // dashboard, Aurora, guide: original buttons

    uint8_t btnCount = 0;
    const HidButtonMapEntry* btns = ResolveEffectiveButtonMap(map, titleId, &btnCount);
    if (!btns) btnCount = 0;
    const uint32_t cells = XPadCells(*io);

    // Macro trigger cells, first macro of a cell only.
    uint32_t macroCells = 0;
    uint32_t out = 0;   // macro mask (kButtonFieldNames bits)
    for (uint8_t i = 0; i < macroCount && i < MAX_MACROS; i++) {
        const uint8_t idx = macros[i].idx;
        if (idx >= XPAD_CELLS || (macroCells & (1u << idx))) continue;
        macroCells |= 1u << idx;
        out |= MacroAdvance(macros[i], s.play[i], now, (cells & (1u << idx)) != 0);
    }

    // Cells a map entry or a macro takes over; the others keep their meaning.
    // An entry to the cell's own button is the original meaning (the Studio writes all 17):
    // it takes nothing, so a trigger mapped to itself stays analog.
    uint32_t taken = macroCells;
    for (uint8_t i = 0; i < btnCount; i++) {
        const uint8_t idx = btns[i].idx;
        if (idx < XPAD_CELLS && MacroFieldBit(btns[i].field) != (1u << kCellMacroBit[idx])) taken |= 1u << idx;
    }
    for (uint8_t i = 0; i < btnCount; i++) {
        const uint8_t idx = btns[i].idx;
        if (idx < XPAD_CELLS && (taken & (1u << idx)) && !(macroCells & (1u << idx)) && (cells & (1u << idx)))
            out |= MacroFieldBit(btns[i].field);
    }
    out |= PadCellsToMacroMask(cells & ~taken & ~((1u << XPAD_LT) | (1u << XPAD_RT)));

    uint16_t known = 0;
    for (int i = 0; i < XPAD_CELLS; i++) known |= kCellXInput[i];
    const uint32_t outCells = MacroMaskToPadCells(out);
    uint16_t b = (uint16_t)(io->buttons & ~known);
    for (int i = 0; i < XPAD_CELLS; i++)
        if (outCells & (1u << i)) b |= kCellXInput[i];
    io->buttons = b;
    const bool ltKeeps = !(taken & (1u << XPAD_LT));
    const bool rtKeeps = !(taken & (1u << XPAD_RT));
    io->lt = (out & MB_L2) ? 255 : ltKeeps ? io->lt : 0;
    io->rt = (out & MB_R2) ? 255 : rtKeeps ? io->rt : 0;
}

uint32_t XPadPacket(uint32_t raw, uint32_t bump, uint32_t* last) {
    uint32_t v = raw + bump;
    if (v < *last) v = *last;
    *last = v;
    return v;
}
