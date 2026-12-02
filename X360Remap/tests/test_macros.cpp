// Macros in X360Remap.json: held combos (2026-11-03), sequences (2026-11-05), and
// the copy of a built-in pad mapping.
// From X360Remap/: cl /EHsc /I. tests/test_macros.cpp mapping.cpp mouse_calibration.cpp
#include <cassert>
#include <cstdio>
#include <string>
#include <cstring>
#include "../mapping.h"

static const uint32_t A = 1u << 0, B = 1u << 1, X = 1u << 2, DOWN = 1u << 16, RIGHT = 1u << 14;

// --- Original Xbox controllers, turbo (repeat), per-game macros (2026-11-28) ---
static const uint32_t R2 = 1u << 7;

static void TestXboxPadIds() {
	assert(IsXboxPadId(0x0000, 0x3601) && IsXboxPadId(0x0000, 0x3604));
	assert(!IsXboxPadId(0x0000, 0x3605) && !IsXboxPadId(0x045E, 0x3601) && !IsXboxPadId(0x0000, 0x3600));
	assert(XboxPadPid(0) == 0x3601 && XboxPadPid(3) == 0x3604 && XboxPadPid(9) == 0x3601 && XboxPadPid(-1) == 0x3601);
}

static void TestRepeatRoundTrip() {
	const char* json =
		"[ { \"vid\": 0, \"pid\": 13825, \"macros\": [ { \"idx\": 7, \"repeat\": true, \"steps\": ["
		"  { \"fields\": [\"r2\"], \"ms\": 50 }, { \"fields\": [], \"ms\": 50 } ] },"
		"  { \"idx\": 3, \"steps\": [ { \"fields\": [\"a_button\"], \"ms\": 40 }, { \"fields\": [\"b_button\"], \"ms\": 40 } ] } ] } ]";
	assert(LoadMappingsFromJson(json));
	const HidDeviceMapping* m = FindMapping(0, 0x3601);
	assert(m && m->macroCount == 2 && m->macros[0].repeat == 1 && m->macros[0].stepCount == 2 && m->macros[1].repeat == 0);
	const std::string saved = SaveMappingsToJson();
	assert(saved.find("\"repeat\"") != std::string::npos && saved.find("\"repeat\"") == saved.rfind("\"repeat\""));
	ClearDynamicMappings();
	assert(LoadMappingsFromJson(saved));
	m = FindMapping(0, 0x3601);
	assert(m && m->macroCount == 2 && m->macros[0].repeat == 1 && m->macros[0].stepCount == 2 && m->macros[1].repeat == 0);
	assert(m->macros[0].steps[0].mask == R2 && m->macros[0].steps[1].mask == 0 && m->macros[0].steps[1].ms == 50);
}

static void TestRepeatPlayback() {
	HidButtonMacro t = {};
	t.idx = 7; t.stepCount = 2; t.repeat = 1;
	t.steps[0].mask = R2; t.steps[0].ms = 50;
	t.steps[1].mask = 0;  t.steps[1].ms = 50;
	MacroPlay p = MacroPlay();
	assert(MacroAdvance(t, p, 0, true) == R2);
	assert(MacroAdvance(t, p, 40, true) == R2);
	assert(MacroAdvance(t, p, 60, true) == 0);
	assert(MacroAdvance(t, p, 110, true) == R2);                  // still held: plays again
	assert(MacroAdvance(t, p, 130, false) == 0 && !p.playing);    // released: stops at once
	assert(MacroAdvance(t, p, 200, false) == 0);
	// Without repeat the same macro plays once.
	t.repeat = 0; p = MacroPlay();
	assert(MacroAdvance(t, p, 0, true) == R2);
	assert(MacroAdvance(t, p, 60, true) == 0);
	assert(MacroAdvance(t, p, 110, true) == 0 && !p.playing);
}

static void TestProfileMacrosWin() {
	const char* json =
		"[ { \"vid\": 121, \"pid\": 6,"
		"  \"macros\": [ { \"idx\": 4, \"fields\": [\"a_button\", \"b_button\"] } ],"
		"  \"profiles\": [ { \"titleId\": 1297287356, \"macros\": [ { \"idx\": 5, \"repeat\": true, \"steps\": ["
		"      { \"fields\": [\"x_button\"], \"ms\": 50 }, { \"fields\": [], \"ms\": 50 } ] } ] },"
		"    { \"titleId\": 1, \"gameName\": \"No macros\" } ] } ]";
	assert(LoadMappingsFromJson(json));
	const HidDeviceMapping* m = FindMapping(121, 6);
	uint8_t n = 0;
	const HidButtonMacro* mc = ResolveEffectiveMacros(m, 0x4D5308BC, &n);
	assert(mc && n == 1 && mc[0].idx == 5 && mc[0].repeat == 1);
	mc = ResolveEffectiveMacros(m, 0x12345678, &n);
	assert(mc && n == 1 && mc[0].idx == 4);
	mc = ResolveEffectiveMacros(m, 1, &n);                         // a profile without macros keeps the device's
	assert(mc && n == 1 && mc[0].idx == 4);
	n = 9;
	assert(ResolveEffectiveMacros(nullptr, 1, &n) == nullptr && n == 0);
	const std::string saved = SaveMappingsToJson();
	ClearDynamicMappings();
	assert(LoadMappingsFromJson(saved));
	mc = ResolveEffectiveMacros(FindMapping(121, 6), 0x4D5308BC, &n);
	assert(mc && n == 1 && mc[0].idx == 5 && mc[0].repeat == 1 && mc[0].stepCount == 2);
	// A profile button override keeps the profile's macros.
	assert(SetProfileButtonOverride(121, 6, 0x4D5308BC, 2, &ButtonsReport::y_button));
	mc = ResolveEffectiveMacros(FindMapping(121, 6), 0x4D5308BC, &n);
	assert(mc && n == 1 && mc[0].idx == 5);
}

static std::string ReadWholeFile(const char* path) {
	FILE* f = fopen(path, "rb");
	assert(f);
	std::string s; char buf[4096]; size_t r;
	while ((r = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, r);
	fclose(f);
	return s;
}

struct Counts { int devices, keys, buttons, axes, macros, profiles, profMacros, profButtons; };
static Counts CountAll() {
	Counts c = {};
	c.devices = (int)g_dynamicMappings.size();
	for (size_t i = 0; i < g_dynamicMappings.size(); i++) {
		const HidDeviceMapping& m = g_dynamicMappings[i];
		c.keys += m.keyMapCount; c.buttons += m.buttonMapCount; c.axes += m.axisMapCount;
		c.macros += m.macroCount; c.profiles += m.profileCount;
		for (uint8_t j = 0; j < m.profileCount; j++) {
			c.profMacros += m.profiles[j].macroCount; c.profButtons += m.profiles[j].buttonMapCount;
		}
	}
	return c;
}

// Review Focus 1: an existing user's file loaded and saved keeps all its content.
static void TestRoundTripKeepsEverything() {
	std::string kit = ReadWholeFile("../tester_kit/X360Remap.json");
	const size_t close = kit.rfind(']');
	assert(close != std::string::npos);
	kit.insert(close,
		", { \"vid\": 121, \"pid\": 6,"
		"  \"axes\": [ { \"usage\": 48, \"field\": \"x\" }, { \"usage\": 49, \"field\": \"y\" } ],"
		"  \"buttons\": [ { \"idx\": 0, \"field\": \"a_button\" }, { \"idx\": 1, \"field\": \"b_button\" } ],"
		"  \"macros\": [ { \"idx\": 6, \"steps\": [ { \"fields\": [\"dpad_down\"], \"ms\": 50 }, { \"fields\": [\"x_button\"], \"ms\": 80 } ] } ],"
		"  \"profiles\": [ { \"titleId\": 1297287356, \"gameName\": \"Metro 2033\", \"buttons\": [ { \"idx\": 2, \"field\": \"y_button\" } ] } ] }");
	assert(LoadMappingsFromJson(kit));
	const Counts first = CountAll();
	assert(first.devices >= 3 && first.keys > 0 && first.macros == 1 && first.profiles == 1 && first.profButtons == 1);
	const std::string s1 = SaveMappingsToJson();
	ClearDynamicMappings();
	assert(LoadMappingsFromJson(s1));
	const Counts second = CountAll();
	assert(memcmp(&first, &second, sizeof(first)) == 0);
	assert(s1 == SaveMappingsToJson());
	assert(s1.find("\"repeat\"") == std::string::npos);   // nothing new written for an old file

	// File with the new parts, read by tests/test_compat_141.cpp (old 1.4.1 parser).
	std::string withNew = s1;
	withNew.insert(withNew.rfind(']'),
		", { \"vid\": 0, \"pid\": 13825, \"buttons\": [ { \"idx\": 0, \"field\": \"b_button\" } ],"
		"  \"macros\": [ { \"idx\": 7, \"repeat\": true, \"steps\": [ { \"fields\": [\"r2\"], \"ms\": 50 }, { \"fields\": [], \"ms\": 50 } ] } ],"
		"  \"profiles\": [ { \"titleId\": 1297287356, \"macros\": [ { \"idx\": 5, \"fields\": [\"a_button\", \"b_button\"] } ] } ] }");
	ClearDynamicMappings();
	assert(LoadMappingsFromJson(withNew));
	const std::string out = SaveMappingsToJson();
	assert(out.find("\"repeat\"") != std::string::npos);
	FILE* f = fopen("tests/compat_new_format.json", "wb");
	assert(f);
	fwrite(out.data(), 1, out.size(), f);
	fclose(f);
}

static void TestReservedIdWithoutAxesLoads() {
	assert(LoadMappingsFromJson("[ { \"vid\": 0, \"pid\": 13826, \"buttons\": [ { \"idx\": 0, \"field\": \"b_button\" } ] } ]"));
	const HidDeviceMapping* m = FindMapping(0, 0x3602);
	assert(m && m->buttonMapCount == 1 && m->axisMapCount == 0 && m->macroCount == 0);
}

int main() {
	TestXboxPadIds();
	TestRepeatRoundTrip();
	TestRepeatPlayback();
	TestProfileMacrosWin();
	TestRoundTripKeepsEverything();
	TestReservedIdWithoutAxesLoads();
	ClearDynamicMappings();
	const char* json =
		"[ { \"vid\": 121, \"pid\": 6,"
		"    \"buttons\": [ { \"idx\": 0, \"field\": \"a_button\" } ],"
		"    \"macros\": [ { \"idx\": 4, \"fields\": [\"a_button\", \"b_button\"] },"
		"                  { \"idx\": 5, \"fields\": [\"x_button\"] },"
		"                  { \"idx\": 6, \"steps\": [ { \"fields\": [\"dpad_down\"], \"ms\": 50 },"
		"                                             { \"fields\": [\"dpad_down\", \"dpad_right\"], \"ms\": 5 },"
		"                                             { \"fields\": [], \"ms\": 9000 },"
		"                                             { \"fields\": [\"dpad_right\", \"x_button\", \"nope\"], \"ms\": 80 } ] } ] } ]";
	assert(LoadMappingsFromJson(json));
	const HidDeviceMapping* m = FindMapping(121, 6);
	assert(m && IsDynamicMapping(m));
	assert(m->macroCount == 2);                     // a single field is not a macro
	assert(m->macros[0].idx == 4 && m->macros[0].stepCount == 1);
	assert(m->macros[0].steps[0].mask == (A | B) && m->macros[0].steps[0].ms == 0);
	const HidButtonMacro& seq = m->macros[1];
	assert(seq.stepCount == 4 && seq.steps[0].mask == DOWN && seq.steps[1].mask == (DOWN | RIGHT));
	assert(seq.steps[1].ms == 16 && seq.steps[2].ms == 5000 && seq.steps[2].mask == 0);   // clamped, a pause
	assert(seq.steps[3].mask == (RIGHT | X));      // unknown names skipped

	// Saved and read back unchanged: a Studio save must not drop them.
	const std::string saved = SaveMappingsToJson();
	assert(saved.find("\"steps\"") != std::string::npos);
	ClearDynamicMappings();
	assert(LoadMappingsFromJson(saved));
	m = FindMapping(121, 6);
	assert(m && m->macroCount == 2 && m->macros[1].stepCount == 4 && m->macros[1].steps[3].ms == 80 && m->buttonMapCount == 1);
	assert(m->macros[0].stepCount == 1 && m->macros[0].steps[0].mask == (A | B));

	// Playback of a held combo: while held only.
	MacroPlay p = {};
	assert(MacroAdvance(m->macros[0], p, 0, false) == 0);
	assert(MacroAdvance(m->macros[0], p, 10, true) == (A | B));
	assert(MacroAdvance(m->macros[0], p, 500, true) == (A | B));
	assert(MacroAdvance(m->macros[0], p, 510, false) == 0 && !p.playing);

	// Playback of a sequence: one press plays it all, even released; every step reaches a read.
	HidButtonMacro s = {};
	s.idx = 1; s.stepCount = 3;
	s.steps[0].mask = DOWN; s.steps[0].ms = 50;
	s.steps[1].mask = DOWN | RIGHT; s.steps[1].ms = 16;
	s.steps[2].mask = RIGHT | X; s.steps[2].ms = 80;
	p = MacroPlay();
	assert(MacroAdvance(s, p, 1000, true) == DOWN);
	assert(MacroAdvance(s, p, 1033, false) == DOWN);          // released: it goes on
	assert(MacroAdvance(s, p, 1066, false) == (DOWN | RIGHT)); // step 0 over at 1050
	assert(MacroAdvance(s, p, 1200, true) == (RIGHT | X));     // a late read still sees step 2; a press now is ignored
	assert(MacroAdvance(s, p, 1250, true) == (RIGHT | X));
	assert(MacroAdvance(s, p, 1290, true) == 0 && !p.playing); // done
	assert(MacroAdvance(s, p, 1300, true) == 0);               // still held: no restart
	assert(MacroAdvance(s, p, 1310, false) == 0);
	assert(MacroAdvance(s, p, 1320, true) == DOWN);            // a new press plays it again

	// A held step at the end lasts while the button is held.
	HidButtonMacro h = {};
	h.stepCount = 2; h.steps[0].mask = A; h.steps[0].ms = 20; h.steps[1].mask = B; h.steps[1].ms = 0;
	p = MacroPlay();
	assert(MacroAdvance(h, p, 0, true) == A);
	assert(MacroAdvance(h, p, 30, true) == B);
	assert(MacroAdvance(h, p, 900, true) == B);
	assert(MacroAdvance(h, p, 910, false) == 0 && !p.playing);

	ButtonsReport r = {};
	ApplyMacroMask(&r, RIGHT | X);
	assert(r.dpad_right == 1 && r.x_button == 1 && r.a_button == 0);

	// A built-in mapping copied into the tables keeps its axes and buttons.
	static const HidAxisMapEntry axes[] = { { HID_USAGE_AXIS_X, &ButtonsReport::x } };
	static const HidButtonMapEntry buttons[] = { { 1, &ButtonsReport::b_button }, { 2, &ButtonsReport::x_button } };
	HidDeviceMapping builtIn = {};
	builtIn.vendorId = 0x1234; builtIn.productId = 0x5678;
	builtIn.axisMap = axes; builtIn.axisMapCount = 1;
	builtIn.buttonMap = buttons; builtIn.buttonMapCount = 2;
	assert(!IsDynamicMapping(&builtIn));
	AddDynamicCopy(builtIn);
	m = FindMapping(0x1234, 0x5678);
	assert(m && IsDynamicMapping(m) && m->axisMapCount == 1 && m->buttonMapCount == 2 && m->macroCount == 0);
	assert(SaveMappingsToJson().find("22136") != std::string::npos);

	printf("macros OK\n");
	return 0;
}
