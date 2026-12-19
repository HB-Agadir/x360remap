#include "mouse_stick_win.h"

#include <cstring>

namespace {
const int32_t kDefaultSensitivity = 10000;     // DEFAULT_MOUSE_SENSITIVITY, console
const int32_t kScaleDivisor = 8;               // SENSITIVITY_SCALE_DIVISOR with the carry (console default)
const int32_t kCarryMax = 32767 * 45;          // kOverflowCarryMax, console

int32_t Carry(int32_t requested, int32_t* carry) {   // ApplyOverflowCarry, console
    int64_t pending = *carry;
    if ((requested > 0 && pending < 0) || (requested < 0 && pending > 0)) pending = 0;
    const int64_t total = pending + (int64_t)requested;
    const int32_t out = total > 32767 ? 32767 : total < -32768 ? -32768 : (int32_t)total;
    int64_t rest = total - out;
    if (rest > kCarryMax) rest = kCarryMax;
    if (rest < -kCarryMax) rest = -kCarryMax;
    *carry = (int32_t)rest;
    return out;
}
}  // namespace

void MouseStickReset(MouseStickState* s) {
    memset(s, 0, sizeof(*s));
    GimxReset(&s->gimx);
}

void MouseToStick(const EffectiveMouseSettings& e, MouseStickState* s, int32_t dx, int32_t dy, uint32_t nowMs,
                  int32_t* stickX, int32_t* stickY) {
    if (e.gimxOn) {
        const uint32_t dt = s->lastMs ? nowMs - s->lastMs : 16;
        s->lastMs = nowMs;
        GimxMouseToStick(e, &s->gimx, dx, e.invertMouseY ? dy : -dy, dt ? dt : 1, stickX, stickY);
        return;
    }
    s->lastMs = nowMs;
    SmoothMouseDelta(&s->smooth, nowMs, &dx, &dy, e.smoothingMs);
    const int32_t sens = e.mouseSensitivity != 0 ? e.mouseSensitivity : kDefaultSensitivity;
    int32_t x = Carry((int32_t)((int64_t)dx * sens / kScaleDivisor), &s->carryX);
    int32_t y = Carry((int32_t)((int64_t)(e.invertMouseY ? dy : -dy) * sens / kScaleDivisor), &s->carryY);
    x = ApplySensitivityCurve(x, e.sensitivityCurveType, e.sensitivityCurveExponent);
    y = ApplySensitivityCurve(y, e.sensitivityCurveType, e.sensitivityCurveExponent);
    if (e.deadzone > 0) {
        if (x > -e.deadzone && x < e.deadzone) x = 0;
        if (y > -e.deadzone && y < e.deadzone) y = 0;
    }
    ApplyAntiDeadzone(&x, &y, e.antiDeadzone, e.antiDeadzoneY);
    *stickX = x;
    *stickY = y;
}
