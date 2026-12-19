// g++ -std=c++11 -I. -o test_install_path tests/test_install_path.cpp && ./test_install_path
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../install_path.h"

static void Expect(const char* path, bool studio, int kind, const char* base) {
	InstallPlace p = ClassifyInstallPath(path, studio);
	if (p.kind != kind || strcmp(p.base, base) != 0) {
		printf("FAIL %s (studio=%d): kind %d base '%s', want %d '%s'\n", path ? path : "(null)", studio, p.kind, p.base, kind, base);
		assert(0);
	}
}

int main() {
	// Zip layout copied to a stick root: both sides find \Device\Mass0\X360RemapStudio.
	Expect("\\Device\\Mass0\\X360Remap.xex", false, INSTALL_USB, "\\Device\\Mass0\\");
	Expect("\\Device\\Mass0\\X360RemapStudio\\X360RemapStudio.xex", true, INSTALL_USB, "\\Device\\Mass0\\");
	// Same layout in a subfolder.
	Expect("\\Device\\Mass1\\Apps\\X360Remap.xex", false, INSTALL_USB, "\\Device\\Mass1\\Apps\\");
	Expect("\\Device\\Mass1\\Apps\\x360remapstudio\\X360RemapStudio.xex", true, INSTALL_USB, "\\Device\\Mass1\\Apps\\");
	// Studio in a renamed folder or at the root: its folder is the base.
	Expect("\\Device\\Mass0\\Studio\\X360RemapStudio.xex", true, INSTALL_USB, "\\Device\\Mass0\\Studio\\");
	Expect("\\Device\\Mass0\\X360RemapStudio.xex", true, INSTALL_USB, "\\Device\\Mass0\\");
	// A folder only starting with the name is not it.
	Expect("\\Device\\Mass0\\X360RemapStudio2\\X360RemapStudio.xex", true, INSTALL_USB, "\\Device\\Mass0\\X360RemapStudio2\\");
	// The plugin never strips its folder.
	Expect("\\Device\\Mass0\\X360RemapStudio\\X360Remap.xex", false, INSTALL_USB, "\\Device\\Mass0\\X360RemapStudio\\");
	// DashLaunch style names.
	Expect("Usb:\\X360Remap.xex", false, INSTALL_USB, "\\Device\\Mass0\\");
	Expect("usb1:\\a\\X360Remap.xex", false, INSTALL_USB, "\\Device\\Mass1\\a\\");
	Expect("usb7:\\X360Remap.xex", false, INSTALL_UNKNOWN, "");
	// Hard drive: old rule, HDD:\X360RemapStudio.
	Expect("\\Device\\Harddisk0\\Partition1\\Plugins\\X360Remap.xex", false, INSTALL_HDD, "");
	Expect("Hdd:\\X360RemapStudio\\X360RemapStudio.xex", true, INSTALL_HDD, "");
	// Internal memory (exact device name not known yet): its folder, whatever the name.
	Expect("\\Device\\BuiltInMuUsb\\Storage\\X360Remap.xex", false, INSTALL_OTHER, "\\Device\\BuiltInMuUsb\\Storage\\");
	Expect("\\Device\\Mu0\\X360RemapStudio\\X360RemapStudio.xex", true, INSTALL_OTHER, "\\Device\\Mu0\\");
	// Unknown: old behaviour.
	Expect("\\Device\\Cdrom0\\default.xex", true, INSTALL_UNKNOWN, "");
	Expect("game:\\default.xex", true, INSTALL_UNKNOWN, "");
	Expect("\\Device\\Mass0", false, INSTALL_UNKNOWN, "");
	Expect("", false, INSTALL_UNKNOWN, "");
	Expect(nullptr, false, INSTALL_UNKNOWN, "");

	// UNICODE_STRING narrowing.
	const wchar_t w[] = L"\\Device\\Mass0\\X360Remap.xex";
	char n[64];
	IpNarrow(w, (unsigned)(wcslen(w) * 2), n, sizeof(n));
	assert(strcmp(n, "\\Device\\Mass0\\X360Remap.xex") == 0);
	IpNarrow(w, (unsigned)(wcslen(w) * 2), n, 8);
	assert(strcmp(n, "\\Device") == 0);
	IpNarrow(nullptr, 10, n, sizeof(n));
	assert(n[0] == 0);

	printf("test_install_path: all passed\n");
	return 0;
}
