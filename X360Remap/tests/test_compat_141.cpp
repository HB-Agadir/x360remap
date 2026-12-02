// Review Focus 2 (2026-11-28): a file written by the new code (original Xbox
// controllers 0000:3601.., "repeat", profile "macros") still loads in the 1.4.1
// parser, and its old devices keep working. Built against the 1.4.1 sources:
//   git archive 062280a X360Remap | tar -x -C <tmp>
//   (from <tmp>/X360Remap) cl /EHsc /I. <this file> mapping.cpp mouse_calibration.cpp
//   run from X360Remap/ after test_macros.exe, which writes tests/compat_new_format.json
#include <cassert>
#include <cstdio>
#include <string>
#include "mapping.h"

int main(int argc, char** argv) {
	const char* path = argc > 1 ? argv[1] : "tests/compat_new_format.json";
	FILE* f = fopen(path, "rb");
	assert(f);
	std::string s; char buf[4096]; size_t r;
	while ((r = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, r);
	fclose(f);
	assert(s.find("\"repeat\"") != std::string::npos);   // the file really has the new parts

	assert(LoadMappingsFromJson(s));
	// Keyboard and mouse of the tester kit.
	const HidDeviceMapping* kb = FindMapping(5426, 555);
	assert(kb && kb->keyMapCount > 0);
	// The USB pad with its axes, buttons, sequence macro and game profile.
	const HidDeviceMapping* pad = FindMapping(121, 6);
	assert(pad && pad->axisMapCount == 2 && pad->buttonMapCount == 2 && pad->macroCount == 1);
	assert(pad->macros[0].stepCount == 2 && pad->macros[0].steps[1].ms == 80);
	assert(pad->profileCount == 1 && pad->profiles[0].buttonMapCount == 1);
	// The original controller entry is loaded as an unknown device: harmless,
	// no USB device has vid 0000.
	const HidDeviceMapping* x = FindMapping(0, 0x3601);
	assert(x && x->macroCount == 1);
	printf("compat 1.4.1 OK\n");
	return 0;
}
