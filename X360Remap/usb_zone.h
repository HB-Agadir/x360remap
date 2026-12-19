#pragma once
// Keyboard / mouse players (HB 2026-12-04). The port's zone (front / rear) is logged and reported,
// it decides nothing: the player chooses with a gesture (UzToggleTarget). Pure functions, no
// console header: tested on PC.
#include <string.h>
#include <stdio.h>

enum { UZ_UNKNOWN = -1, UZ_FRONT = 0, UZ_REAR = 1 };

// From usb_port_names.txt (the Studio's port assistant): "3:1 front-left", "2:0 rear-1".
static inline int UzZoneFromNames(const char* names, unsigned c, unsigned p) {
	for (const char* s = names; s && *s; ) {
		unsigned lc = 99, lp = 99;
		char key[24] = "";
		if (sscanf(s, "%u:%u %23s", &lc, &lp, key) == 3 && lc == c && lp == p) {
			if (!strncmp(key, "front-", 6)) return UZ_FRONT;
			if (!strncmp(key, "rear-", 5)) return UZ_REAR;
			return UZ_UNKNOWN;
		}
		const char* nl = strchr(s, '\n');
		s = nl ? nl + 1 : 0;
	}
	return UZ_UNKNOWN;
}

// Ports learned per board from the assistant's reports. Trinity (HB's Slim, 2026-12-04 report):
// front = controller 3 (3:0, 3:1), rear = controller 2 (2:0, 2:2, 2:3).
// shortcut: one board known; add a board when its reports agree.
static inline int UzZoneFromBoard(unsigned char smcType, unsigned c) {
	if ((smcType >> 4) == 5) return c == 3 ? UZ_FRONT : c == 2 ? UZ_REAR : UZ_UNKNOWN;
	return UZ_UNKNOWN;
}

static inline int UzZone(const char* names, unsigned char smcType, unsigned c, unsigned p) {
	const int z = UzZoneFromNames(names, c, p);
	return z != UZ_UNKNOWN ? z : UzZoneFromBoard(smcType, c);
}

// Another keyboard / mouse playing. group = its player (deviceContext), port = c*8+p or -1.
struct UzMember { unsigned group; int port; bool mouse, keyboard; };

// HB 2026-12-04: the player chooses. Every keyboard / mouse joins the same player; a second set
// (a mouse where a mouse already plays, a keyboard where a keyboard already plays) gets a hint.
// The two interfaces of one dongle are one set: same port, never "second".
static inline bool UzIsSecondSet(const UzMember* m, int n, unsigned group, int port, bool mouse, bool keyboard) {
	for (int i = 0; i < n; i++)
		if (m[i].group == group && !(port >= 0 && m[i].port == port) && ((mouse && m[i].mouse) || (keyboard && m[i].keyboard)))
			return true;
	return false;
}

// The gesture on a device: -1 = leave and become a new player (others of another plug share its
// player), else the group to join (it plays alone: back with the first other keyboard / mouse),
// -2 = nothing to do (no other keyboard / mouse anywhere).
static inline int UzToggleTarget(const UzMember* m, int n, unsigned group, int port) {
	for (int i = 0; i < n; i++)
		if (m[i].group == group && !(port >= 0 && m[i].port == port)) return -1;
	for (int i = 0; i < n; i++)
		if (m[i].group != group) return (int)m[i].group;
	return -2;
}
