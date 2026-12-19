// install_path.h - which storage an .xex was loaded from, read from its loader path
// (LDR_DATA_TABLE_ENTRY FullDllName). Shared by the plugin and the Studio. Pure, tested
// off console: tests/test_install_path.cpp.
//
// Rule (2026-12-03, HB): the working folder goes where the user installed X360Remap.
// Installed on a USB stick or internal memory = never create HDD:\X360RemapStudio.
// The zip puts X360Remap.xex next to the X360RemapStudio folder that holds the Studio,
// so both sides find the same folder: <base>\X360RemapStudio.
// Hard drive installs keep HDD:\X360RemapStudio as before (existing settings stay put).
#pragma once
#include <string.h>

enum InstallKind { INSTALL_UNKNOWN = 0, INSTALL_HDD = 1, INSTALL_USB = 2, INSTALL_OTHER = 3 };

struct InstallPlace {
	int kind;
	char base[128];   // INSTALL_USB / INSTALL_OTHER: object path of the folder that holds
	                  // X360RemapStudio, ending with '\' ("\Device\Mass0\"); else empty
};

static inline bool IpStartsI(const char* s, const char* p) {
	for (; *p; s++, p++) {
		char a = *s, b = *p;
		if (a >= 'A' && a <= 'Z') a += 32;
		if (b >= 'A' && b <= 'Z') b += 32;
		if (a != b) return false;
	}
	return true;
}

// path: the loader path, narrowed to ASCII. studio: true for X360RemapStudio.xex, whose
// own folder named X360RemapStudio IS the working folder (base = its parent).
static inline InstallPlace ClassifyInstallPath(const char* path, bool studio) {
	InstallPlace r;
	r.kind = INSTALL_UNKNOWN;
	r.base[0] = '\0';
	if (!path || !*path) return r;
	if (IpStartsI(path, "\\Device\\Harddisk0\\") || IpStartsI(path, "hdd:") || IpStartsI(path, "hdd1:")) {
		r.kind = INSTALL_HDD;
		return r;
	}
	char obj[160];
	if (IpStartsI(path, "usb")) {
		// "Usb:\..." / "Usb1:\..." (DashLaunch style) -> \Device\MassN\...
		const char* p = path + 3;
		int n = 0;
		if (*p >= '0' && *p <= '2') n = *p++ - '0';
		if (p[0] != ':' || p[1] != '\\') return r;
		if (strlen(p + 1) + 14 >= sizeof(obj)) return r;
		strcpy(obj, "\\Device\\Mass0");
		obj[12] = (char)('0' + n);
		strcat(obj, p + 1);
	} else if (IpStartsI(path, "\\Device\\") && !IpStartsI(path, "\\Device\\Cdrom")) {
		if (strlen(path) >= sizeof(obj)) return r;
		strcpy(obj, path);
	} else {
		return r;   // "game:", unknown names: old behaviour
	}
	// Folder of the file: cut after the last '\'. It must lie past "\Device\<name>\".
	char* last = strrchr(obj, '\\');
	const char* dev = strchr(obj + 8, '\\');
	if (!last || !dev || last < dev) return r;
	last[1] = '\0';
	if (studio && last > dev) {
		char* prev = last - 1;
		while (prev > obj && *prev != '\\') prev--;
		if (prev >= dev && IpStartsI(prev + 1, "X360RemapStudio\\") && strlen(prev + 1) == 16)
			prev[1] = '\0';
	}
	if (strlen(obj) >= sizeof(r.base)) return r;
	strcpy(r.base, obj);
	r.kind = IpStartsI(obj, "\\Device\\Mass") ? INSTALL_USB : INSTALL_OTHER;
	return r;
}

// UNICODE_STRING (length in bytes) -> ASCII, for ClassifyInstallPath.
static inline void IpNarrow(const wchar_t* w, unsigned lengthBytes, char* out, unsigned outSize) {
	unsigned n = lengthBytes / 2, i = 0;
	if (!w) n = 0;
	for (; i < n && i + 1 < outSize; i++) out[i] = (char)(w[i] & 0x7F);
	out[i] = '\0';
}
