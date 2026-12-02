#pragma once
// Console info panel (HB, 2026-11-21): the player picks what it shows, in a row or a
// column, in one of the four corners. Shared by the plugin (main.cpp) and the Studio
// preview (application/overlay_preview.cpp), so both draw the same panel.
// Header only, no Xbox API: tests/test_hud_stats.cpp.
#include <stdio.h>
#include <string.h>

// stats_items bits (overlay_settings.txt). The default is what the line showed before.
enum {
	HUD_ST_FPS = 1, HUD_ST_TEMPS = 2, HUD_ST_CLOCK = 4, HUD_ST_USB = 8,
	HUD_ST_DISK = 16, HUD_ST_MEM = 32, HUD_ST_NET = 64,
};
const unsigned HUD_ST_DEFAULT = HUD_ST_FPS | HUD_ST_TEMPS, HUD_ST_ALL = 127;
// Icons inside the panel text: characters 1-5, drawn from hud_icons.h (HudBigGlyph).
enum { HUD_ICON_DOWN = 1, HUD_ICON_UP = 2, HUD_ICON_USB = 3, HUD_ICON_RAM = 4, HUD_ICON_HDD = 5 };
// stats_corner: top right is the old place and the default.
enum { HUD_CORNER_TR = 0, HUD_CORNER_TL = 1, HUD_CORNER_BL = 2, HUD_CORNER_BR = 3 };

// What the console reports; a negative value = not known yet, and its item is left out.
struct HudStatsValues {
	int fps;
	int cpuC, gpuC;               // 0 or less: not read (temperatures off, or not in a game yet)
	int hour, minute;
	int keyboards, mice, pads;    // USB devices the plugin drives
	int diskFreeMB, memFreeMB;
	int link;                     // XNET_ETHERNET_LINK_* bits, 0 = no cable
	int rxBps, txBps;             // bytes a second through the console's sockets; negative = not counted
};

const int HUD_ST_MAX = 7, HUD_ST_CHARS = 40, HUD_ST_LINE = 160;
const int HUD_ST_LINE_STEP = 22;  // a 18-pixel line + 4 between lines

// Sizes over 10 shown without a decimal ("12 GB"), under 10 with one ("3.4 GB").
static void HudStatsSize(char* out, int size, int mb, const char* gb, const char* mbName) {
	if (mb >= 10240) _snprintf(out, size - 1, "%d %s", mb / 1024, gb);
	else if (mb >= 1024) _snprintf(out, size - 1, "%d.%d %s", mb / 1024, mb % 1024 * 10 / 1024, gb);
	else _snprintf(out, size - 1, "%d %s", mb, mbName);
	out[size - 1] = 0;
}

// Bytes a second: "35 KB/s" under 1 MB, "1.2 MB/s" above (Ko / Mo in French).
static void HudStatsRate(char* out, int size, int bps, bool fr) {
	if (bps >= 1048576) _snprintf(out, size - 1, "%d.%d %s", bps / 1048576, bps % 1048576 * 10 / 1048576, fr ? "Mo/s" : "MB/s");
	else _snprintf(out, size - 1, "%d %s", bps / 1024, fr ? "Ko/s" : "KB/s");
	out[size - 1] = 0;
}

// One string per item, in a fixed order. The panel font has no accents: French or English.
static int HudStatsItems(const HudStatsValues& v, unsigned mask, bool fr, char out[HUD_ST_MAX][HUD_ST_CHARS]) {
	int n = 0;
	char size[24];
	if ((mask & HUD_ST_FPS) && v.fps >= 0) _snprintf(out[n++], HUD_ST_CHARS - 1, "FPS %d", v.fps);
	if ((mask & HUD_ST_TEMPS) && v.cpuC > 0) _snprintf(out[n++], HUD_ST_CHARS - 1, "CPU %dC  GPU %dC", v.cpuC, v.gpuC);
	if ((mask & HUD_ST_CLOCK) && v.hour >= 0) _snprintf(out[n++], HUD_ST_CHARS - 1, "%02d:%02d", v.hour, v.minute);
	if ((mask & HUD_ST_USB) && v.keyboards >= 0) {
		char* o = out[n++];
		int at = _snprintf(o, HUD_ST_CHARS - 1, "%c", HUD_ICON_USB);   // HB: an icon, not the word
		if (v.keyboards > 0) at += _snprintf(o + at, HUD_ST_CHARS - 1 - at, fr ? " CLAVIER" : " KEYBOARD");
		if (v.mice > 0) at += _snprintf(o + at, HUD_ST_CHARS - 1 - at, fr ? " SOURIS" : " MOUSE");
		if (v.pads == 1) at += _snprintf(o + at, HUD_ST_CHARS - 1 - at, fr ? " MANETTE" : " PAD");
		if (v.pads > 1) at += _snprintf(o + at, HUD_ST_CHARS - 1 - at, fr ? " MANETTES x%d" : " PADS x%d", v.pads);
		if (!v.keyboards && !v.mice && !v.pads) _snprintf(o + at, HUD_ST_CHARS - 1 - at, fr ? " AUCUN" : " NONE");
	}
	if ((mask & HUD_ST_DISK) && v.diskFreeMB >= 0) {
		HudStatsSize(size, sizeof(size), v.diskFreeMB, fr ? "GO" : "GB", fr ? "MO" : "MB");
		_snprintf(out[n++], HUD_ST_CHARS - 1, fr ? "%c %s LIBRES" : "%c %s FREE", HUD_ICON_HDD, size);
	}
	if ((mask & HUD_ST_MEM) && v.memFreeMB >= 0) {
		HudStatsSize(size, sizeof(size), v.memFreeMB, fr ? "GO" : "GB", fr ? "MO" : "MB");
		_snprintf(out[n++], HUD_ST_CHARS - 1, fr ? "%c %s LIBRES" : "%c %s FREE", HUD_ICON_RAM, size);
	}
	if ((mask & HUD_ST_NET) && v.link >= 0) {
		// XNET_ETHERNET_LINK_ACTIVE 1, 100MBPS 2, 10MBPS 4, WIRELESS 0x20 (xbox/winsockx.h); 100M = megabits
		const char* kind = (v.link & 0x20) ? "WIFI" : (fr ? "CABLE" : "WIRED");
		char* o = out[n++];
		if (!(v.link & 1)) { _snprintf(o, HUD_ST_CHARS - 1, fr ? "RESEAU COUPE" : "NETWORK OFF"); }
		else if (v.rxBps >= 0 && v.txBps >= 0) {
			// HB (2026-11-22): the live rate with down / up icons, no link text.
			char rx[16], tx[16];
			HudStatsRate(rx, sizeof(rx), v.rxBps, fr);
			HudStatsRate(tx, sizeof(tx), v.txBps, fr);
			_snprintf(o, HUD_ST_CHARS - 1, "%c %s  %c %s", HUD_ICON_DOWN, rx, HUD_ICON_UP, tx);
		} else {   // socket calls not counted (yet): the link
			_snprintf(o, HUD_ST_CHARS - 1, "%s%s", kind, (v.link & 2) ? " 100M" : (v.link & 4) ? " 10M" : "");
		}
	}
	for (int i = 0; i < n; i++) out[i][HUD_ST_CHARS - 1] = 0;
	return n;
}

// A row: every item on one line, 3 spaces apart. A column: one item per line.
static int HudStatsLines(char items[HUD_ST_MAX][HUD_ST_CHARS], int n, bool vertical, char lines[HUD_ST_MAX][HUD_ST_LINE]) {
	if (vertical) {
		for (int i = 0; i < n; i++) { strncpy(lines[i], items[i], HUD_ST_LINE - 1); lines[i][HUD_ST_LINE - 1] = 0; }
		return n;
	}
	if (!n) return 0;
	lines[0][0] = 0;
	for (int i = 0; i < n; i++) {
		if (i) strncat(lines[0], "   ", HUD_ST_LINE - 1 - strlen(lines[0]));
		strncat(lines[0], items[i], HUD_ST_LINE - 1 - strlen(lines[0]));
	}
	return 1;
}

// Panel and first text line for `lines` lines, the widest `widest` pixels wide, kept on
// screen. Same margins as the old line: 12 pixels from the side, 4 from the top or bottom.
struct HudStatsBox { int x, y, w, h, textX, textY; };
static HudStatsBox HudStatsPlace(int corner, int widest, int lines, int screenW, int screenH) {
	HudStatsBox b;
	b.w = widest + 20;
	b.h = 26 + (lines > 1 ? (lines - 1) * HUD_ST_LINE_STEP : 0);
	const bool right = corner == HUD_CORNER_TR || corner == HUD_CORNER_BR;
	const bool bottom = corner == HUD_CORNER_BL || corner == HUD_CORNER_BR;
	b.x = right ? screenW - 12 - b.w : 12;
	if (b.x < 0) b.x = 0;
	b.y = bottom ? screenH - 4 - b.h : 4;
	if (b.y < 0) b.y = 0;
	b.textX = b.x + 10;
	b.textY = b.y + 4;
	return b;
}

// Every panel to draw, one per line in a column: each as wide as its own text, against the
// corner's side, 2 pixels apart. One panel as wide as the widest line overflowed the GPU
// list in draw_mode 2 (2026-11-22, Metro 2033: 7 lines with the network rate). A row is
// one panel. widths[k] = pixel width of line k; returns the number of boxes in out.
const int HUD_ST_CHIP_H = 22, HUD_ST_CHIP_STEP = 24;
static int HudStatsPlaceAll(int corner, bool vertical, const int* widths, int n, int screenW, int screenH, HudStatsBox* out) {
	if (n <= 0) return 0;
	if (!vertical) { out[0] = HudStatsPlace(corner, widths[0], 1, screenW, screenH); return 1; }
	const bool right = corner == HUD_CORNER_TR || corner == HUD_CORNER_BR;
	const bool bottom = corner == HUD_CORNER_BL || corner == HUD_CORNER_BR;
	int y = bottom ? screenH - 4 - ((n - 1) * HUD_ST_CHIP_STEP + HUD_ST_CHIP_H) : 4;
	if (y < 0) y = 0;
	for (int k = 0; k < n; k++) {
		HudStatsBox& b = out[k];
		b.w = widths[k] + 20;
		b.h = HUD_ST_CHIP_H;
		b.x = right ? screenW - 12 - b.w : 12;
		if (b.x < 0) b.x = 0;
		b.y = y + k * HUD_ST_CHIP_STEP;
		b.textX = b.x + 10;
		b.textY = b.y + 2;
	}
	return n;
}
