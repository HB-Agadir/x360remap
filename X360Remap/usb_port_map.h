// usb_port_map.h - the USB port map the plugin learns at every plug (2026-12-03, HB: "the
// player will not plug the keyboard / mouse into one or two ports only; record every plug").
// Pure logic, tested off console: tests/test_usb_port_map.cpp.
//
// A port is "controller:port" as the USB report prints it (HB's Slim: front right 3:0, front
// left 3:1). A keyboard / mouse is full speed, so it shows on the full-speed controller (1 or 3).
// The plugin polls which root-hub ports hold a device node; a HID add is put on the port whose
// node appeared last, within a few seconds (node addresses can stay the same after a replug,
// so only a seen absent -> present change, or our own reset of that port, counts).
// File usb_port_map.txt, one line per port and device:
//   3:1 24ae:2015 keyboard+mouse count=3 last=2026-12-03 18:40
#pragma once
#include <stdio.h>
#include <string.h>

enum { UPM_KEYBOARD = 1, UPM_MOUSE = 2, UPM_HID = 4 };
enum { UPM_MAX = 24, UPM_CTRL = 4, UPM_PORTS = 8 };

struct UpmEntry {
	unsigned ctrl, port;
	unsigned short vid, pid;
	unsigned kinds;
	unsigned count;
	char last[20];   // "YYYY-MM-DD HH:MM"
};

struct UpmMap {
	UpmEntry e[UPM_MAX];
	int n;
};

static inline unsigned UpmKind(int subclass, int protocol) {
	if (subclass == 1 && protocol == 1) return UPM_KEYBOARD;
	if (subclass == 1 && protocol == 2) return UPM_MOUSE;
	return UPM_HID;
}

static inline bool UpmHasPort(const UpmMap* m, unsigned c, unsigned p) {
	for (int i = 0; i < m->n; i++)
		if (m->e[i].ctrl == c && m->e[i].port == p) return true;
	return false;
}

// One HID add put on port c:p. newPlug: false for the 2nd interface of the same plug (a
// keyboard + mouse dongle adds twice): kinds merge, count does not grow.
// Returns 1 when c:p was not in the map before (a new port), 0 when known, -1 when full.
static inline int UpmRecord(UpmMap* m, unsigned c, unsigned p, unsigned short vid, unsigned short pid,
	unsigned kinds, const char* when, bool newPlug) {
	const bool newPort = !UpmHasPort(m, c, p);
	UpmEntry* e = nullptr;
	for (int i = 0; i < m->n && !e; i++)
		if (m->e[i].ctrl == c && m->e[i].port == p && m->e[i].vid == vid && m->e[i].pid == pid) e = &m->e[i];
	if (!e) {
		if (m->n >= UPM_MAX) return -1;
		e = &m->e[m->n++];
		memset(e, 0, sizeof(*e));
		e->ctrl = c; e->port = p; e->vid = vid; e->pid = pid;
		newPlug = true;
	}
	e->kinds |= kinds;
	if (newPlug) e->count++;
	strncpy(e->last, when ? when : "", sizeof(e->last) - 1);
	e->last[sizeof(e->last) - 1] = '\0';
	return newPort ? 1 : 0;
}

static inline int UpmPortCount(const UpmMap* m) {
	int n = 0;
	for (int i = 0; i < m->n; i++) {
		bool seen = false;
		for (int k = 0; k < i && !seen; k++) seen = m->e[k].ctrl == m->e[i].ctrl && m->e[k].port == m->e[i].port;
		if (!seen) n++;
	}
	return n;
}

static inline void UpmKindText(unsigned kinds, char* out, size_t size) {
	out[0] = '\0';
	const char* names[3] = { "keyboard", "mouse", "hid" };
	for (int b = 0; b < 3; b++) {
		if (!(kinds & (1u << b))) continue;
		if (out[0]) strncat(out, "+", size - strlen(out) - 1);
		strncat(out, names[b], size - strlen(out) - 1);
	}
	if (!out[0]) strncpy(out, "hid", size - 1);
}

static inline unsigned UpmKindParse(const char* t) {
	unsigned k = 0;
	if (strstr(t, "keyboard")) k |= UPM_KEYBOARD;
	if (strstr(t, "mouse")) k |= UPM_MOUSE;
	if (strstr(t, "hid")) k |= UPM_HID;
	return k ? k : UPM_HID;
}

// Whole file. Returns the bytes written (without the final 0).
static inline size_t UpmFormat(const UpmMap* m, char* out, size_t size) {
	size_t len = 0;
	int w = _snprintf(out, size, "# X360Remap USB port map - written by the plugin at every plug (controller:port device kind)\r\n");
	if (w < 0 || (size_t)w >= size) { out[0] = '\0'; return 0; }
	len = (size_t)w;
	for (int i = 0; i < m->n; i++) {
		char kinds[32];
		UpmKindText(m->e[i].kinds, kinds, sizeof(kinds));
		w = _snprintf(out + len, size - len, "%u:%u %04x:%04x %s count=%u last=%s\r\n", m->e[i].ctrl, m->e[i].port,
			m->e[i].vid, m->e[i].pid, kinds, m->e[i].count, m->e[i].last);
		if (w < 0 || (size_t)w >= size - len) break;
		len += (size_t)w;
	}
	out[len] = '\0';
	return len;
}

static inline void UpmParse(const char* text, UpmMap* m) {
	m->n = 0;
	while (text && *text && m->n < UPM_MAX) {
		const char* eol = strchr(text, '\n');
		char line[128];
		size_t l = eol ? (size_t)(eol - text) : strlen(text);
		if (l >= sizeof(line)) l = sizeof(line) - 1;
		memcpy(line, text, l);
		line[l] = '\0';
		text = eol ? eol + 1 : text + strlen(text);
		unsigned c, p, vid, pid, count = 0;
		char kinds[32] = "", last[20] = "";
		if (line[0] == '#') continue;
		const int got = sscanf(line, "%u:%u %4x:%4x %31s count=%u last=%19[^\r\n]", &c, &p, &vid, &pid, kinds, &count, last);
		if (got < 5 || c >= UPM_CTRL || p >= UPM_PORTS) continue;
		UpmEntry* e = &m->e[m->n++];
		e->ctrl = c; e->port = p; e->vid = (unsigned short)vid; e->pid = (unsigned short)pid;
		e->kinds = UpmKindParse(kinds);
		e->count = got >= 6 ? count : 1;
		strncpy(e->last, last, sizeof(e->last) - 1);
		e->last[sizeof(e->last) - 1] = '\0';
	}
}

// Which port a HID add at addTick belongs to: the present port whose node appeared last,
// from 5 s before to 1.5 s after the add (polling lag). appeared 0 = never seen appear.
// Returns c * UPM_PORTS + p, or -1.
static inline int UpmFindPort(const unsigned long appeared[UPM_CTRL][UPM_PORTS],
	const bool present[UPM_CTRL][UPM_PORTS], unsigned long addTick) {
	int best = -1;
	unsigned long bestAt = 0;
	for (int c = 0; c < UPM_CTRL; c++)
		for (int p = 0; p < UPM_PORTS; p++) {
			const unsigned long a = appeared[c][p];
			if (!present[c][p] || !a) continue;
			const long d = (long)(addTick - a);   // > 0: appeared before the add
			if (d > 5000 || d < -1500) continue;
			if (best < 0 || (long)(a - bestAt) > 0) { best = c * UPM_PORTS + p; bestAt = a; }
		}
	return best;
}

// Port assistant (2026-12-03, HB): which port got a plug between two reads of the map (an entry
// that is new or whose count grew). Returns c * UPM_PORTS + p, or -1.
static inline int UpmNewPlug(const UpmMap* before, const UpmMap* now) {
	for (int i = 0; i < now->n; i++) {
		const UpmEntry& e = now->e[i];
		unsigned was = 0;
		for (int k = 0; k < before->n; k++)
			if (before->e[k].ctrl == e.ctrl && before->e[k].port == e.port && before->e[k].vid == e.vid && before->e[k].pid == e.pid) was = before->e[k].count;
		if (e.count > was) return (int)(e.ctrl * UPM_PORTS + e.port);
	}
	return -1;
}

// Boot deferral (2026-12-18, HB: "I don't want to replug every time"): a HID device plugged at
// power-on is put aside, its handle noted. For a plain device (a pad) that handle IS the node of
// its root-hub port, so its port is reset even if never learned or named "occupied" (a HID device
// sits there now). Microsoft devices are not noted: a console's built-in devices are Microsoft's.
static inline bool UpmDeferAdd(unsigned long* list, int* n, int max, unsigned short vid, unsigned long node) {
	if (!node || vid == 0x045e || *n >= max) return false;
	for (int i = 0; i < *n; i++)
		if (list[i] == node) return false;
	list[(*n)++] = node;
	return true;
}

static inline bool UpmDeferredHere(const unsigned long* list, int n, unsigned long node) {
	for (int i = 0; node && i < n; i++)
		if (list[i] == node) return true;
	return false;
}

// Does the root-hub port node portNode hold a device put aside at boot? Either the node itself
// (a plain device) or one of its children (the interfaces of a dongle). poolMem is the
// controller's node pool at address pool, 16-byte nodes: byte 13 parent index, 14 first child,
// 15 next sibling, 0xFF = none (read on HB's Slim, kernel 17559). A child counts only if it
// points back at the port: the pools of two controllers overlap, so an index alone could land
// on another controller's port (a USB stick).
static inline bool UpmPortHoldsDeferred(const unsigned char* poolMem, unsigned long pool, unsigned long portNode,
	const unsigned long* list, int n) {
	if (UpmDeferredHere(list, n, portNode)) return true;
	if (!poolMem || portNode < pool || portNode >= pool + 0x1000 || ((portNode - pool) & 15)) return false;
	const unsigned portIdx = (portNode - pool) / 16;
	unsigned idx = poolMem[portIdx * 16 + 14];
	for (int step = 0; idx != 0xFF && step < 8; step++) {
		const unsigned char* node = poolMem + idx * 16;
		if (node[13] == portIdx && UpmDeferredHere(list, n, pool + idx * 16)) return true;
		idx = node[15];
	}
	return false;
}

static inline unsigned long UpmWordAt(const unsigned char* p) {   // big-endian, as in console memory
	return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3];
}

// Does the root-hub port node portNode hold a HID device the console bound before the plugin
// loaded (2026-12-18, HB: devices plugged at power-on are enumerated before our hook, so nothing
// is put aside)? Word 1 of a node is its class driver entry: the port node itself or one of its
// interfaces (children pointing back at it) on the HID driver (hidEntry), or a plain device with
// no driver at all (a generic pad nothing took). A USB stick or disk is always bound to the
// mass-storage driver, so it never matches. hidEntry 0 = HID driver not found: drivers ignored.
static inline bool UpmPortHoldsHid(const unsigned char* poolMem, unsigned long pool, unsigned long portNode,
	unsigned long hidEntry) {
	if (!poolMem || portNode < pool || portNode >= pool + 0x1000 || ((portNode - pool) & 15)) return false;
	const unsigned portIdx = (portNode - pool) / 16;
	const unsigned char* port = poolMem + portIdx * 16;
	if (hidEntry && UpmWordAt(port + 4) == hidEntry) return true;
	unsigned idx = port[14];
	if (idx == 0xFF) return UpmWordAt(port) == 0 && UpmWordAt(port + 4) == 0;
	for (int step = 0; idx != 0xFF && step < 8; step++) {
		const unsigned char* node = poolMem + idx * 16;
		if (node[13] == portIdx && hidEntry && UpmWordAt(node + 4) == hidEntry) return true;
		idx = node[15];
	}
	return false;
}
