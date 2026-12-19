// console_model.h - which Xbox 360 board this is, from the SMC (2026-12-03, HB: show the model
// like Aurora / DashLaunch, so the USB port maps can be told apart per model).
// SMC command 0x12 = "get SMC version": reply byte 1 = SMC program type, bytes 2-3 = version
// (smc360 docs/ipc.md). The program type follows the board (smc360 docs/versions.md):
// 0x12/0x13 Xenon, 0x21 Zephyr, 0x31 Falcon, 0x41 Jasper, 0x51 Trinity, 0x62 Corona,
// 0x71 Winchester. Pure, tested off console: tests/test_console_model.cpp.
#pragma once

static inline const char* ConsoleBoardName(unsigned char smcType) {
	switch (smcType >> 4) {
	case 1: return "Xenon";
	case 2: return "Zephyr";
	case 3: return "Falcon";
	case 4: return "Jasper";
	case 5: return "Trinity";
	case 6: return "Corona";
	case 7: return "Winchester";
	default: return "unknown";
	}
}

// Fat = the original model, Slim, E.
static inline const char* ConsoleFamily(unsigned char smcType) {
	const int b = smcType >> 4;
	if (b >= 1 && b <= 4) return "Fat";
	if (b == 5 || b == 6) return "Slim";
	if (b == 7) return "E";
	return "unknown";
}
