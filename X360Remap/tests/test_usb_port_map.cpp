// cl /nologo /EHsc tests\test_usb_port_map.cpp && test_usb_port_map.exe
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../usb_port_map.h"

static void UpmTestHex(unsigned char* out, const char* s) {   // "AABBCCDD ..." -> 16 bytes
	for (int i = 0; i < 16; i++) {
		while (*s == ' ') s++;
		unsigned v = 0; sscanf(s, "%2x", &v); out[i] = (unsigned char)v; s += 2;
	}
}

int main() {
	UpmMap m;
	m.n = 0;
	// Rapoo dongle on front left 3:1: keyboard then mouse interface of the same plug.
	assert(UpmRecord(&m, 3, 1, 0x24ae, 0x2015, UPM_KEYBOARD, "2026-12-03 18:40", true) == 1);
	assert(UpmRecord(&m, 3, 1, 0x24ae, 0x2015, UPM_MOUSE, "2026-12-03 18:40", false) == 0);
	assert(m.n == 1 && m.e[0].count == 1 && m.e[0].kinds == (UPM_KEYBOARD | UPM_MOUSE));
	// Replug on the same port: counted, not new.
	assert(UpmRecord(&m, 3, 1, 0x24ae, 0x2015, UPM_KEYBOARD, "2026-12-03 19:00", true) == 0);
	assert(m.e[0].count == 2 && strcmp(m.e[0].last, "2026-12-03 19:00") == 0);
	// Another device on a known port: a new line, not a new port.
	assert(UpmRecord(&m, 3, 1, 0x046d, 0xc077, UPM_MOUSE, "2026-12-03 19:05", false) == 0);
	assert(m.n == 2 && m.e[1].count == 1);
	// Front right: a new port.
	assert(UpmRecord(&m, 3, 0, 0x24ae, 0x2015, UPM_KEYBOARD, "2026-12-03 19:10", true) == 1);
	assert(UpmPortCount(&m) == 2);
	assert(UpmKind(1, 1) == UPM_KEYBOARD && UpmKind(1, 2) == UPM_MOUSE && UpmKind(0, 0) == UPM_HID);

	// File round trip.
	char text[2048];
	assert(UpmFormat(&m, text, sizeof(text)) > 0);
	assert(strstr(text, "3:1 24ae:2015 keyboard+mouse count=2 last=2026-12-03 19:00\r\n"));
	UpmMap back;
	UpmParse(text, &back);
	assert(back.n == 3);
	for (int i = 0; i < 3; i++) {
		assert(back.e[i].ctrl == m.e[i].ctrl && back.e[i].port == m.e[i].port);
		assert(back.e[i].vid == m.e[i].vid && back.e[i].pid == m.e[i].pid);
		assert(back.e[i].kinds == m.e[i].kinds && back.e[i].count == m.e[i].count);
		assert(strcmp(back.e[i].last, m.e[i].last) == 0);
	}
	// Bad lines are skipped, LF only works, a hand-written line without count is kept.
	UpmParse("# c\nnonsense\n9:1 24ae:2015 mouse\n3:2 1234:abcd mouse\n3:9 1:1 hid\n", &back);
	assert(back.n == 1 && back.e[0].port == 2 && back.e[0].pid == 0xabcd && back.e[0].count == 1);
	UpmParse("", &back);
	assert(back.n == 0);
	// Small buffer: no overflow.
	char tiny[40];
	UpmFormat(&m, tiny, sizeof(tiny));
	assert(strlen(tiny) < sizeof(tiny));

	// Full map: -1, nothing written past the end.
	UpmMap full;
	full.n = 0;
	for (int i = 0; i < UPM_MAX; i++) UpmRecord(&full, 1, 0, (unsigned short)i, 1, UPM_HID, "", true);
	assert(UpmRecord(&full, 1, 0, 0xffff, 1, UPM_HID, "", true) == -1 && full.n == UPM_MAX);

	// Attribution.
	unsigned long appeared[UPM_CTRL][UPM_PORTS];
	bool present[UPM_CTRL][UPM_PORTS];
	memset(appeared, 0, sizeof(appeared));
	memset(present, 0, sizeof(present));
	present[3][3] = true;                      // internal device, always there: never appeared
	present[1][0] = true; appeared[1][0] = 1000;   // USB stick plugged long ago
	assert(UpmFindPort(appeared, present, 100000) == -1);
	present[3][1] = true; appeared[3][1] = 99000;  // Rapoo plugged 1 s before its add
	assert(UpmFindPort(appeared, present, 100000) == 3 * UPM_PORTS + 1);
	appeared[3][0] = 100800; present[3][0] = true;  // seen after the add (polling lag): the newest wins
	assert(UpmFindPort(appeared, present, 100000) == 3 * UPM_PORTS + 0);
	present[3][0] = false;                     // gone again: not it
	assert(UpmFindPort(appeared, present, 100000) == 3 * UPM_PORTS + 1);
	assert(UpmFindPort(appeared, present, 106000) == -1);   // too old
	// Tick wrap.
	memset(appeared, 0, sizeof(appeared));
	appeared[3][1] = 0xFFFFFF00ul;
	assert(UpmFindPort(appeared, present, 0x00000100ul) == 3 * UPM_PORTS + 1);

	UpmMap lm;
	lm.n = 0;

	// Assistant: which port got the plug between two reads.
	UpmMap before = lm, now = lm;
	assert(UpmNewPlug(&before, &now) == -1);
	UpmRecord(&now, 3, 1, 1, 1, UPM_KEYBOARD, "2026-12-03 20:00", true);   // replug, known port
	assert(UpmNewPlug(&before, &now) == 3 * UPM_PORTS + 1);
	now = lm;
	UpmRecord(&now, 2, 3, 9, 9, UPM_MOUSE, "2026-12-03 20:00", true);       // new port
	assert(UpmNewPlug(&before, &now) == 2 * UPM_PORTS + 3);
	UpmRecord(&before, 2, 3, 9, 9, UPM_MOUSE, "", true);                     // both reads have it once
	assert(UpmNewPlug(&before, &now) == -1);

	// Boot deferral (2026-12-18): HID devices put aside at power-on, found again by their port node.
	unsigned long deferred[3];
	int nd = 0;
	assert(UpmDeferAdd(deferred, &nd, 3, 0x0079, 0xE1EBF9C0));
	assert(!UpmDeferAdd(deferred, &nd, 3, 0x0079, 0xE1EBF9C0));   // same node twice
	assert(!UpmDeferAdd(deferred, &nd, 3, 0x045e, 0xE1EBF990));   // Microsoft: may be built in
	assert(!UpmDeferAdd(deferred, &nd, 3, 0x24ae, 0));
	assert(UpmDeferAdd(deferred, &nd, 3, 0x24ae, 0xE1EBFA70) && UpmDeferAdd(deferred, &nd, 3, 1, 0xE1EBFA60));
	assert(!UpmDeferAdd(deferred, &nd, 3, 2, 0xE1EBFA50) && nd == 3);   // full
	assert(UpmDeferredHere(deferred, nd, 0xE1EBF9C0) && !UpmDeferredHere(deferred, nd, 0xE1EBF9B0));
	assert(!UpmDeferredHere(deferred, nd, 0));

	// Which ports hold a deferred device: node bytes read on HB's Slim (2026-12-18, xbdm getmem),
	// controller 3, pool e1ebf980. Port 3:0 f9c0 = the pad itself, port 3:1 f9b0 = the Rapoo dongle
	// (interfaces fa70 and fa60 put aside at boot), port 3:3 f9a0 = nothing put aside.
	static unsigned char mem[0x1000];
	memset(mem, 0, sizeof(mem));
	const unsigned long pool = 0xE1EBF980;
	struct { unsigned idx; unsigned char b[4]; } nodes[] = {
		{ 0x02, { 0xFF, 0x05, 0x0D, 0x03 } }, { 0x03, { 0xFF, 0x05, 0x0F, 0x04 } }, { 0x04, { 0xFF, 0x05, 0xFF, 0xFF } },
		{ 0x05, { 0xFF, 0xFF, 0x10, 0xFF } }, { 0x0D, { 0xFF, 0x02, 0xFF, 0x0C } }, { 0x0E, { 0xFF, 0x03, 0xFF, 0xFF } },
		{ 0x0F, { 0xFF, 0x03, 0xFF, 0x0E } } };
	for (size_t i = 0; i < sizeof(nodes) / sizeof(nodes[0]); i++) memcpy(mem + nodes[i].idx * 16 + 12, nodes[i].b, 4);
	nd = 0;
	UpmDeferAdd(deferred, &nd, 3, 0x0079, 0xE1EBF9C0);
	UpmDeferAdd(deferred, &nd, 3, 0x24ae, 0xE1EBFA70);
	UpmDeferAdd(deferred, &nd, 3, 0x24ae, 0xE1EBFA60);
	assert(UpmPortHoldsDeferred(mem, pool, 0xE1EBF9C0, deferred, nd));    // pad: its own node
	assert(UpmPortHoldsDeferred(mem, pool, 0xE1EBF9B0, deferred, nd));    // dongle: child of the port
	assert(!UpmPortHoldsDeferred(mem, pool, 0xE1EBF9A0, deferred, nd));   // USB stick port: never
	assert(!UpmPortHoldsDeferred(mem, pool, 0xE1EBF380, deferred, nd));   // outside the pool
	mem[0x0F * 16 + 13] = 0x02;   // a child that does not point back at the port: not taken
	mem[0x0E * 16 + 13] = 0x02;
	assert(!UpmPortHoldsDeferred(mem, pool, 0xE1EBF9B0, deferred, nd));

	// Devices bound by the console BEFORE the plugin loaded (2026-12-18 evening boot, nothing put
	// aside): full nodes read on HB's Slim. Word 1 = the class driver entry; 80172274 is the HID
	// driver (its AddDevice, entry + 0xC, is HidAddDevice 800E4D68), 80172258 mass storage.
	// Pool f980: f990 and f9c0 = storage / network (80172258), f9a0 = internal receiver (other
	// drivers), f9b0 = Rapoo dongle (interfaces f9f0 / fa00 on the HID driver).
	// Pool f380: f3a0 = the generic pad, no driver bound at all.
	static const char* dumpA[] = {
		"E1EBE6AC 00000000 01000000 FFFF04FF",
		"801A86E0 80172258 5140010C FF00FFFF",
		"00000000 00000000 0F08061B FF051003",
		"00000000 00000000 0708051B FF0508FF",
		"801A87E0 80172258 4140040C FF00FF01",
		"E1EBE4E4 00000000 03000000 FFFF02FF",
		"E1EBFA90 8017C2E8 C940038C FFFFFFFF",
		"801A9080 80172274 0708051D FF03FFFF",
		"801A9000 80172274 0708051D FF03FF07",
		"80189130 80172954 0F08061D FF02FFFF",
		"801874F4 80172598 0F08061D FF02FF09",
		"80188B90 80172954 0F08061D FF02FF0A",
		"80187080 80172598 0F08061D FF02FF0B",
		"801885F0 80172954 0F08061D FF02FF0C",
		"80186C0C 80172598 0F08061D FF02FF0D",
		"80188050 80172954 0F08061D FF02FF0E",
		"80186798 80172598 0F08061D FF02FF0F" };
	static const char* dumpB[] = {
		"E1EBE5D4 00000000 00000000 FFFFFFFF",
		"E1EBE3F4 00000000 02000000 FFFF02FF",
		"00000000 00000000 2A080214 FF01FFFF" };
	static unsigned char memA[0x1000], memB[0x1000];
	memset(memA, 0, sizeof(memA)); memset(memB, 0, sizeof(memB));
	for (size_t i = 0; i < sizeof(dumpA) / sizeof(dumpA[0]); i++) UpmTestHex(memA + i * 16, dumpA[i]);
	for (size_t i = 0; i < sizeof(dumpB) / sizeof(dumpB[0]); i++) UpmTestHex(memB + i * 16, dumpB[i]);
	const unsigned long hid = 0x80172274;
	assert(UpmPortHoldsHid(memA, 0xE1EBF980, 0xE1EBF9B0, hid));    // Rapoo dongle: its interfaces
	assert(!UpmPortHoldsHid(memA, 0xE1EBF980, 0xE1EBF990, hid));   // USB stick: mass storage, never
	assert(!UpmPortHoldsHid(memA, 0xE1EBF980, 0xE1EBF9C0, hid));   // storage / network, never
	assert(!UpmPortHoldsHid(memA, 0xE1EBF980, 0xE1EBF9A0, hid));   // internal receiver, never
	assert(UpmPortHoldsHid(memB, 0xE1EBF380, 0xE1EBF3A0, hid));    // pad with no driver
	assert(!UpmPortHoldsHid(memB, 0xE1EBF380, 0xE1EBF980, hid));   // outside the pool
	assert(!UpmPortHoldsHid(memA, 0xE1EBF980, 0xE1EBF9B0, 0));     // HID driver unknown: dongle not taken
	assert(UpmWordAt(memA + 7 * 16 + 4) == 0x80172274);

	printf("test_usb_port_map: all passed\n");
	return 0;
}
