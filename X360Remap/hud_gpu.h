#pragma once
// In-game overlay drawn by the GPU (draw_mode 2), after XenonFPS by Pooka (MIT,
// github.com/pookatv/XenonFPS). VdSwap only queues the swap: the game's resolve
// into the front buffer runs on the GPU later and painted over what the CPU drew
// (the flicker of draw_mode 0). Here each overlay pixel becomes a one-dword
// MEM_WRITE packet in a list the GPU runs from the ring, AFTER the game's own
// commands. Multi-dword MEM_WRITE did not work on XenonFPS's console: one each.
// Header only, no Xbox API: tests/test_hud_gpu.cpp.
#include <stdint.h>

// Texel index of (x, y) in a tiled 32-bit surface (XGAddress2DTiledOffset).
static uint32_t TiledOffset32(uint32_t x, uint32_t y, uint32_t alignedWidth) {
	const uint32_t macro = ((x >> 5) + (y >> 5) * (alignedWidth >> 5)) << 9;
	const uint32_t micro = ((x & 7) + ((y & 6) << 2)) << 2;
	const uint32_t off = macro + ((micro & ~15u) << 1) + (micro & 15) + ((y & 8) << 5) + ((y & 1) << 4);
	return (((off & ~511u) << 3) + ((off & 448) << 2) + (off & 63) + ((y & 16) << 7) +
		((((y & 8) >> 2) + (x >> 3)) & 3) * 64) >> 2;
}

// CPU address -> physical address as the GPU sees it, 0 outside the ranges known
// (XenonFPS: 0xE0000000 and up carries an extra 0x1000).
static uint32_t HudGpuPhys(uint32_t va) {
	if (va >= 0xA0000000u && va < 0xE0000000u) return va & 0x1FFFFFFFu;
	if (va >= 0xE0000000u) return (va & 0x1FFFFFFFu) + 0x1000u;
	return 0;
}

// The 64 ring dwords VdSwap filled: the kernel's fence at [0..3], one NOP over [4..63]
// (header 0xC03A1000 = 59 payload dwords, [5..63]). Anything else: not touched.
const uint32_t HUD_GPU_FENCE = 0xC0025800, HUD_GPU_NOP59 = 0xC03A1000;
const uint32_t HUD_GPU_INDIRECT = 0xC0013F00, HUD_GPU_NOP56 = 0xC0371000, HUD_GPU_MEM_WRITE = 0xC0013D00;

static bool HudGpuRingMatches(const volatile uint32_t* rb) { return rb[0] == HUD_GPU_FENCE && rb[4] == HUD_GPU_NOP59; }

struct HudGpuList {
	volatile uint32_t* cmd;
	uint32_t count, capacity;   // dwords
	bool capped;                // a pixel did not fit: the rest of the overlay is not drawn
};

// One pixel: 3 dwords. Endian 8in32 (| 2): memory ends up as the CPU would have
// written `value`, so the colours packed for draw_mode 0 stay right.
static void HudGpuWrite(HudGpuList& l, uint32_t phys, uint32_t value) {
	if (l.count + 3 > l.capacity) { l.capped = true; return; }
	l.cmd[l.count++] = HUD_GPU_MEM_WRITE;
	l.cmd[l.count++] = phys | 2;
	l.cmd[l.count++] = value;
}

// Two steps, with a sync between (main.cpp): first the payload, still inside the
// NOP so the GPU skips it if it reads now, then the header that turns the NOP into
// INDIRECT_BUFFER (list) + NOP over [8..63]. Reversed, the GPU could jump to a
// half-written address.
static void HudGpuRingPayload(volatile uint32_t* rb, uint32_t listPhys, uint32_t dwords) {
	rb[5] = listPhys;
	rb[6] = dwords;
	rb[7] = HUD_GPU_NOP56;
}
static void HudGpuRingHeader(volatile uint32_t* rb) { rb[4] = HUD_GPU_INDIRECT; }
