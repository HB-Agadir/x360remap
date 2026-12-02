// cl /nologo /EHsc tests\test_hud_stats.cpp && test_hud_stats.exe
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../hud_stats.h"

int main() {
	HudStatsValues v = { 60, 45, 52, 21, 5, 1, 1, 2, 123456, 212, 0x1 | 0x2, 1310720, 35 * 1024 };
	char items[HUD_ST_MAX][HUD_ST_CHARS], lines[HUD_ST_MAX][HUD_ST_LINE];

	// The default is the old line, word for word apart from the spacing inside the temperatures.
	int n = HudStatsItems(v, HUD_ST_DEFAULT, false, items);
	assert(n == 2 && !strcmp(items[0], "FPS 60") && !strcmp(items[1], "CPU 45C  GPU 52C"));
	assert(HudStatsLines(items, n, false, lines) == 1 && !strcmp(lines[0], "FPS 60   CPU 45C  GPU 52C"));

	n = HudStatsItems(v, HUD_ST_ALL, true, items);
	assert(n == 7);
	assert(!strcmp(items[2], "21:05"));
	assert(!strcmp(items[3], "\x03 CLAVIER SOURIS MANETTES x2"));
	assert(!strcmp(items[4], "\x05 120 GO LIBRES"));
	assert(!strcmp(items[5], "\x04 212 MO LIBRES"));
	assert(!strcmp(items[6], "\x01 1.2 Mo/s  \x02 35 Ko/s"));
	assert(HudStatsLines(items, n, true, lines) == 7 && !strcmp(lines[6], "\x01 1.2 Mo/s  \x02 35 Ko/s"));

	// Unknown values are left out; temperatures off = no temperature item.
	HudStatsValues u = { -1, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
	assert(HudStatsItems(u, HUD_ST_ALL, false, items) == 0);
	assert(HudStatsLines(items, 0, false, lines) == 0);
	u.keyboards = u.mice = u.pads = 0;
	u.link = 0x21 & ~1;   // wireless, no link
	u.diskFreeMB = 3481;
	n = HudStatsItems(u, HUD_ST_ALL, false, items);
	assert(n == 3 && !strcmp(items[0], "\x03 NONE") && !strcmp(items[1], "\x05 3.3 GB FREE") && !strcmp(items[2], "NETWORK OFF"));
	u.link = 0x21;
	assert(HudStatsItems(u, HUD_ST_NET, false, items) == 1 && !strcmp(items[0], "WIFI"));
	u.link = 0x5; u.rxBps = 0; u.txBps = 500;   // not hooked yet: the link (WIFI above); hooked and idle: 0
	assert(HudStatsItems(u, HUD_ST_NET, false, items) == 1 && !strcmp(items[0], "\x01 0 KB/s  \x02 0 KB/s"));
	u.rxBps = 12 * 1048576 + 996148; u.txBps = 999 * 1024;   // the longest line still fits
	assert(HudStatsItems(u, HUD_ST_NET, false, items) == 1 && !strcmp(items[0], "\x01 12.9 MB/s  \x02 999 KB/s"));

	// Corners: the old place is top right, panel right edge 12 from the side, 4 from the top.
	HudStatsBox b = HudStatsPlace(HUD_CORNER_TR, 200, 1, 1280, 720);
	assert(b.x == 1280 - 12 - 220 && b.y == 4 && b.w == 220 && b.h == 26 && b.textX == b.x + 10 && b.textY == 8);
	b = HudStatsPlace(HUD_CORNER_BL, 200, 3, 1280, 720);
	assert(b.x == 12 && b.h == 26 + 44 && b.y + b.h == 716);
	b = HudStatsPlace(HUD_CORNER_BR, 2000, 1, 1280, 720);   // wider than the screen: kept on it
	assert(b.x == 0);

	// A column: one panel per line, each its own width, against the corner's side.
	const int widths[3] = { 70, 330, 55 };
	HudStatsBox boxes[HUD_ST_MAX];
	assert(HudStatsPlaceAll(HUD_CORNER_TR, true, widths, 3, 1280, 720, boxes) == 3);
	assert(boxes[0].w == 90 && boxes[1].w == 350 && boxes[0].x + boxes[0].w == 1268 && boxes[1].x + boxes[1].w == 1268);
	assert(boxes[0].y == 4 && boxes[1].y == 4 + HUD_ST_CHIP_STEP && boxes[2].textY == boxes[2].y + 2);
	assert(HudStatsPlaceAll(HUD_CORNER_BL, true, widths, 3, 1280, 720, boxes) == 3);
	assert(boxes[2].x == 12 && boxes[2].y + boxes[2].h == 716);
	// A row stays one panel.
	assert(HudStatsPlaceAll(HUD_CORNER_TR, false, widths, 1, 1280, 720, boxes) == 1 && boxes[0].h == 26 && boxes[0].w == 90);
	printf("hud stats OK\n");
	return 0;
}
