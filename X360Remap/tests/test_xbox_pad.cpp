// Original Xbox 360 controllers: remap, turbo, macros, safety exit (2026-11-28).
// From X360Remap/: cl /nologo /EHsc /I. tests/test_xbox_pad.cpp xbox_pad.cpp mapping.cpp mouse_calibration.cpp
#include <cassert>
#include <cstdio>
#include <cstring>
#include "../xbox_pad.h"

// XINPUT_GAMEPAD.wButtons values (no SDK header on PC).
enum { DU = 0x0001, DD = 0x0002, DL = 0x0004, DR = 0x0008, START = 0x0010, BACK = 0x0020,
       L3 = 0x0040, R3 = 0x0080, LB = 0x0100, RB = 0x0200, GUIDE = 0x0400,
       A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000 };
// Cell indexes, kPadFieldNames order.
enum { C_A, C_B, C_X, C_Y, C_LB, C_RB, C_LT, C_RT, C_L3, C_R3, C_START, C_BACK, C_GUIDE, C_DU, C_DD, C_DL, C_DR };
static uint32_t Bit(int cell) { return 1u << cell; }

static const char* kOne = "[ { \"vid\": 0, \"pid\": 13825, \"buttons\": [ { \"idx\": 0, \"field\": \"b_button\" }, { \"idx\": 1, \"field\": \"a_button\" } ] } ]";

static XPad Pad(uint16_t buttons, uint8_t lt = 0, uint8_t rt = 0) {
	XPad p; memset(&p, 0, sizeof(p)); p.buttons = buttons; p.lt = lt; p.rt = rt; p.lx = 100; p.ry = -200;
	return p;
}
static const HidDeviceMapping* Load(const char* json) {
	assert(LoadMappingsFromJson(json));
	return FindMapping(XBOX_PAD_VID, XBOX_PAD_PID_BASE);
}
static const char* TurboRt =
	"[ { \"vid\": 0, \"pid\": 13825, \"macros\": [ { \"idx\": 7, \"repeat\": true, \"steps\": ["
	"  { \"fields\": [\"r2\"], \"ms\": 50 }, { \"fields\": [], \"ms\": 50 } ] } ] } ]";

static void TestCells() {
	assert(XPadCells(Pad(A | BACK, 59, 60)) == (Bit(C_A) | Bit(C_BACK) | Bit(C_RT)));
	assert(XPadCells(Pad(GUIDE | DR | R3)) == (Bit(C_GUIDE) | Bit(C_DR) | Bit(C_R3)));
}

static void TestSwapAB() {
	const HidDeviceMapping* m = Load(kOne);
	XPadSlotState s = {};
	XPad io = Pad(A);
	XPadApply(m, 0, true, s, 1000, &io);
	assert(io.buttons == B && io.lx == 100 && io.ry == -200);   // sticks untouched
	io = Pad(B);
	XPadApply(m, 0, true, s, 1010, &io);
	assert(io.buttons == A);
	// Off a game (dashboard, Aurora, the guide): the original buttons.
	io = Pad(A);
	XPadApply(m, 0, false, s, 1015, &io);
	assert(io.buttons == A);
	io = Pad(A | B);
	XPadApply(m, 0, true, s, 1020, &io);
	assert(io.buttons == (A | B));
}

static void TestUnmappedKeeps() {
	const HidDeviceMapping* m = Load("[ { \"vid\": 0, \"pid\": 13825, \"buttons\": [ { \"idx\": 0, \"field\": \"b_button\" } ] } ]");
	XPadSlotState s = {};
	XPad io = Pad(X, 128, 0);
	XPadApply(m, 0, true, s, 1000, &io);
	assert(io.buttons == X && io.lt == 128 && io.rt == 0);
}

static void TestTriggerAsButton() {
	const HidDeviceMapping* m = Load("[ { \"vid\": 0, \"pid\": 13825, \"buttons\": [ { \"idx\": 6, \"field\": \"a_button\" } ] } ]");
	XPadSlotState s = {};
	XPad io = Pad(0, 200, 0);
	XPadApply(m, 0, true, s, 1000, &io);
	assert(io.buttons == A && io.lt == 0);
	// A button sent to a trigger presses it fully.
	m = Load("[ { \"vid\": 0, \"pid\": 13825, \"buttons\": [ { \"idx\": 0, \"field\": \"r2\" } ] } ]");
	io = Pad(A);
	XPadApply(m, 0, true, s, 1010, &io);
	assert(io.buttons == 0 && io.rt == 255);
}

static void TestTurboOnlyInGame() {
	const HidDeviceMapping* m = Load(TurboRt);
	XPadSlotState s = {};
	// Dashboard: RT is a plain trigger.
	for (uint32_t t = 0; t <= 200; t += 20) {
		XPad io = Pad(0, 0, 200);
		XPadApply(m, 0, false, s, t, &io);
		assert(io.rt == 200);
	}
	// In a game: pulses 50 ms on / 50 ms off.
	XPadSlotState g = {};
	XPad io = Pad(0, 0, 200); XPadApply(m, 0, true, g, 1000, &io); assert(io.rt == 255);
	io = Pad(0, 0, 200); XPadApply(m, 0, true, g, 1040, &io); assert(io.rt == 255);
	io = Pad(0, 0, 200); XPadApply(m, 0, true, g, 1060, &io); assert(io.rt == 0);
	io = Pad(0, 0, 200); XPadApply(m, 0, true, g, 1110, &io); assert(io.rt == 255);
	io = Pad(0, 0, 0);   XPadApply(m, 0, true, g, 1130, &io); assert(io.rt == 0);
}

// Review Focus 3.
static void TestTurboStopsOnReloadAndTitleChange() {
	const HidDeviceMapping* m = Load(TurboRt);
	XPadSlotState s = {};
	XPad io = Pad(0, 0, 200); XPadApply(m, 0, true, s, 1000, &io); assert(io.rt == 255);
	m = Load("[ { \"vid\": 0, \"pid\": 13825, \"buttons\": [ { \"idx\": 0, \"field\": \"b_button\" } ] } ]");
	io = Pad(0, 0, 200); XPadApply(m, 0, true, s, 1020, &io); assert(io.rt == 200);   // plain trigger again, no stuck press
	m = Load(TurboRt);   // reloaded again, trigger still held: starts clean from step 0
	io = Pad(0, 0, 200); XPadApply(m, 0, true, s, 1040, &io); assert(io.rt == 255);
	io = Pad(0, 0, 200); XPadApply(m, 0, true, s, 1100, &io); assert(io.rt == 0);
	io = Pad(0, 0, 200); XPadApply(m, 0, false, s, 1120, &io); assert(io.rt == 200);   // game left: plain trigger
	io = Pad(0, 0, 0);   XPadApply(m, 0, false, s, 1140, &io); assert(io.rt == 0);
	io = Pad(0, 0, 0);   XPadApply(m, 0, true, s, 1160, &io); assert(io.rt == 0);     // back in a game: nothing pending
	io = Pad(0, 0, 0);   XPadApply(nullptr, 0, true, s, 1180, &io); assert(io.rt == 0 && io.buttons == 0);
}

// Review Focus 4.
static void TestStateResetsAfterSilence() {
	const HidDeviceMapping* m = Load(TurboRt);
	XPadSlotState s = {};
	XPad io = Pad(0, 0, 200); XPadApply(m, 0, true, s, 1000, &io); assert(io.rt == 255);
	io = Pad(0, 0, 0); XPadApply(m, 0, true, s, 1600, &io); assert(io.rt == 0 && io.buttons == 0);
	io = Pad(0, 0, 200); XPadApply(m, 0, true, s, 1620, &io); assert(io.rt == 255);   // a fresh press, from step 0
	// Safety combo: 2 s, a gap, 1.5 s is not 3 s held.
	XPadSlotState k = {};
	uint32_t t = 10000;
	for (; t < 12000; t += 50) assert(!XPadSafetyTick(k, Pad(GUIDE | BACK), t));
	t += 600;
	for (uint32_t e = t + 1500; t < e; t += 50) assert(!XPadSafetyTick(k, Pad(GUIDE | BACK), t));
	assert(!k.suspended);
}

// Review Focus 5.
static void TestMacroTriggerNotRemapped() {
	const HidDeviceMapping* m = Load(
		"[ { \"vid\": 0, \"pid\": 13825, \"buttons\": [ { \"idx\": 7, \"field\": \"a_button\" } ],"
		"  \"macros\": [ { \"idx\": 7, \"fields\": [\"x_button\", \"y_button\"] }, { \"idx\": 7, \"fields\": [\"b_button\", \"l1\"] } ] } ]");
	XPadSlotState s = {};
	XPad io = Pad(0, 0, 255);
	XPadApply(m, 0, true, s, 1000, &io);
	assert(io.buttons == (X | Y) && io.rt == 0);
	io = Pad(0, 0, 255);
	XPadApply(m, 0, true, s, 1020, &io);
	assert(io.buttons == (X | Y));
	// Off a game nothing is changed: the trigger is a plain trigger.
	io = Pad(0, 0, 255);
	XPadApply(m, 0, false, s, 1040, &io);
	assert(io.buttons == 0 && io.rt == 255);
}

static void TestSafetyExit() {
	const HidDeviceMapping* m = Load(kOne);
	XPadSlotState s = {};
	int fired = 0;
	for (uint32_t t = 0; t < 2999; t += 1) fired += XPadSafetyTick(s, Pad(GUIDE | BACK), 1000 + t) ? 1 : 0;
	assert(fired == 0 && !s.suspended);
	fired += XPadSafetyTick(s, Pad(GUIDE | BACK), 1000 + 3000) ? 1 : 0;
	fired += XPadSafetyTick(s, Pad(GUIDE | BACK), 1000 + 3010) ? 1 : 0;
	assert(fired == 1 && s.suspended && s.notifySuspend);
	XPad io = Pad(A);
	XPadApply(m, 0, true, s, 4100, &io);
	assert(io.buttons == A);   // left alone until reboot
	// The fallback combo works the same way.
	XPadSlotState f = {};
	bool any = false;
	for (uint32_t t = 0; t <= 3000; t += 100) any = XPadSafetyTick(f, Pad(BACK | START | LB), 5000 + t) || any;
	assert(any && f.suspended);
	// Released before 3 s: nothing.
	XPadSlotState r = {};
	for (uint32_t t = 0; t < 2000; t += 100) XPadSafetyTick(r, Pad(GUIDE | BACK), t + 1);
	XPadSafetyTick(r, Pad(GUIDE), 2001);
	for (uint32_t t = 0; t < 2000; t += 100) XPadSafetyTick(r, Pad(GUIDE | BACK), 2100 + t);
	assert(!r.suspended);
}

static void TestOrderConversion() {
	for (int i = 0; i < 17; i++) {
		const uint32_t m = 1u << i;
		assert(PadCellsToMacroMask(MacroMaskToPadCells(m)) == m);
		assert(MacroMaskToPadCells(PadCellsToMacroMask(m)) == m);
	}
	assert(PadCellsToMacroMask(Bit(C_START)) == (1u << 9) && PadCellsToMacroMask(Bit(C_DU)) == (1u << 15));
}

// Review C1: a Studio save writes every cell, triggers to themselves; they stay analog.
static void TestIdentityTriggersStayAnalog() {
	const HidDeviceMapping* m = Load("[ { \"vid\": 0, \"pid\": 13825, \"buttons\": [ { \"idx\": 0, \"field\": \"b_button\" },"
		" { \"idx\": 6, \"field\": \"l2\" }, { \"idx\": 7, \"field\": \"r2\" } ] } ]");
	XPadSlotState s = {};
	XPad io = Pad(0, 30, 128);
	XPadApply(m, 0, true, s, 1000, &io);
	assert(io.rt == 128 && io.lt == 30);
	io = Pad(A, 0, 0);
	XPadApply(m, 0, true, s, 1010, &io);
	assert(io.buttons == B);
}

// Review I2: what the game gets as packet number never goes down for one controller.
static void TestPacketNeverDecreases() {
	uint32_t last = 0;
	assert(XPadPacket(100, 50, &last) == 150);
	assert(XPadPacket(101, 3, &last) == 150);      // the bump of another slot is smaller: held
	assert(XPadPacket(200, 3, &last) == 203);
	assert(XPadPacket(200, 3, &last) == 203);
}

int main() {
	TestIdentityTriggersStayAnalog();
	TestPacketNeverDecreases();
	TestCells();
	TestSwapAB();
	TestUnmappedKeeps();
	TestTriggerAsButton();
	TestTurboOnlyInGame();
	TestTurboStopsOnReloadAndTitleChange();
	TestStateResetsAfterSilence();
	TestMacroTriggerNotRemapped();
	TestSafetyExit();
	TestOrderConversion();
	ClearDynamicMappings();
	printf("xbox_pad OK\n");
	return 0;
}
