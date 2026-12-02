// cl /nologo /EHsc tests\test_hud_gpu.cpp && test_hud_gpu.exe
#include <assert.h>
#include <stdio.h>
#include "../hud_gpu.h"
#include "../hud_color.h"

// XenonFPS's own tiled offset (bytes, 1280-wide surface), to check ours against an independent one.
static uint32_t XenonTiledOff(uint32_t x, uint32_t y) {
	uint32_t outer = ((y >> 5) * 40 + (x >> 5)) << 6;
	uint32_t inner = (((y >> 1) & 7) << 3) | (x & 7);
	uint32_t oib = (outer | inner) << 2;
	uint32_t bank = (y >> 4) & 1;
	uint32_t pipe = ((x >> 3) & 3) ^ (((y >> 3) & 1) << 1);
	return ((y & 1) << 4) | (pipe << 6) | (bank << 11) | (oib & 15) | (((oib >> 4) & 1) << 5) |
		(((oib >> 5) & 7) << 8) | ((oib >> 8) << 12);
}

int main() {
	for (uint32_t y = 0; y < 720; y++)
		for (uint32_t x = 0; x < 1280; x++)
			if (TiledOffset32(x, y, 1280) * 4 != XenonTiledOff(x, y)) {
				printf("tiled offset differs at %u,%u\n", x, y);
				assert(0);
			}

	assert(HudGpuPhys(0x9FFFFFFF) == 0);
	assert(HudGpuPhys(0xA1234000) == 0x01234000);
	assert(HudGpuPhys(0xDFFFF000) == 0x1FFFF000);
	assert(HudGpuPhys(0xE1234000) == 0x01235000);

	uint32_t ring[64];
	for (int i = 0; i < 64; i++) ring[i] = 0x11111111;
	ring[0] = HUD_GPU_FENCE;
	assert(!HudGpuRingMatches(ring));
	ring[4] = HUD_GPU_NOP59;
	assert(HudGpuRingMatches(ring));

	uint32_t cmd[7];
	HudGpuList l = { cmd, 0, 7, false };
	HudGpuWrite(l, 0x01235000, 0xAABBCCDD);
	HudGpuWrite(l, 0x01235004, 0x01020304);
	assert(l.count == 6 && !l.capped);
	assert(cmd[0] == 0xC0013D00 && cmd[1] == (0x01235000 | 2) && cmd[2] == 0xAABBCCDD);
	assert(cmd[4] == (0x01235004 | 2));
	HudGpuWrite(l, 0x01235008, 0);   // 6 + 3 > 7: refused whole, never half a packet
	assert(l.count == 6 && l.capped);

	// The payload alone leaves the NOP header: a GPU reading now still skips 59 dwords.
	HudGpuRingPayload(ring, 0x00400000, 6);
	assert(ring[4] == HUD_GPU_NOP59 && ring[5] == 0x00400000 && ring[6] == 6 && ring[7] == HUD_GPU_NOP56);
	HudGpuRingHeader(ring);
	assert(ring[4] == HUD_GPU_INDIRECT);
	// INDIRECT_BUFFER (1 + 2 dwords) + NOP header (1) + 56 = 60 dwords, exactly the old NOP area [4..63].
	assert(3 + 1 + (((HUD_GPU_NOP56 >> 16) & 0x3FFF) + 1) == 60);
	assert(1 + (((HUD_GPU_NOP59 >> 16) & 0x3FFF) + 1) == 60);
	assert(ring[0] == HUD_GPU_FENCE && ring[63] == 0x11111111);

	assert(HudMixRgb(0x7BE36A, 0x0E1318, 15) == 0x7BE36A);
	assert(HudMixRgb(0x7BE36A, 0x0E1318, 0) == 0x0E1318);
	assert(HudMixRgb(0xFFFFFF, 0x000000, 8) == 0x888888);   // (255*8 + 7) / 15 = 136
	printf("hud gpu OK\n");
	return 0;
}
