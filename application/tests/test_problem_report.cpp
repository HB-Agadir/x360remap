// cl /nologo /EHsc /I.. test_problem_report.cpp && test_problem_report.exe
#include <assert.h>
#include <stdio.h>
#include <string>
#include "../problem_report.h"

static bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

int main() {
	std::string log;
	for (int i = 1; i <= 200; i++) {
		char line[64];
		sprintf(line, "[%d ms] line %03d\r\n", i * 10, i);
		log += line;
	}
	const std::string r = BuildProblemReport("[1234 ms] EXCEPTION polling thread: code=c0000005\r\n", log, "1.4.1", 80);
	assert(Has(r, "Studio: 1.4.1\n"));
	assert(Has(r, "Problem: [1234 ms] EXCEPTION polling thread: code=c0000005\n"));   // CR/LF trimmed
	assert(Has(r, "line 200"));     // the end of the log is kept
	assert(Has(r, "line 121"));     // exactly the last 80 lines
	assert(!Has(r, "line 120"));
	assert(!Has(r, "\r"));          // one line ending everywhere
	// The start of the log (version, console, devices) is kept too, once.
	assert(Has(r, "line 001\n") && Has(r, "line 030\n") && !Has(r, "line 031\n"));
	assert(Has(r, "--- start of X360Remap_plugin.log ---\n"));

	// Heartbeat lines (one per second) say nothing: dropped, so 80 useful lines remain.
	std::string hb = "[1 ms] X360Remap v1.4.1\n";
	for (int i = 0; i < 300; i++) hb += "[2 ms] Heartbeat polling: alive (phase=1)\n";
	hb += "[3 ms] Unknown controller VID:1234\n";
	const std::string h = BuildProblemReport("p", hb, "1.4.1", 80);
	assert(!Has(h, "Heartbeat polling: alive"));
	assert(Has(h, "X360Remap v1.4.1\n") && Has(h, "Unknown controller VID:1234\n"));
	const size_t firstVer = h.find("X360Remap v1.4.1");
	assert(h.find("X360Remap v1.4.1", firstVer + 1) == std::string::npos);   // a short log is not printed twice

	// Short log, no trailing newline, empty problem line: nothing lost, nothing invented.
	const std::string s = BuildProblemReport("", "only line", "1.4.1", 80);
	assert(Has(s, "Problem: (none)\n"));
	assert(Has(s, "only line\n"));
	assert(Has(BuildProblemReport("x", "", "1.4.1", 80), "(log empty)"));
	// The problem can be from the session before a reboot (or a freeze): take the log that has it.
	const std::string line = "[1234 ms] EXCEPTION x\r\n";
	assert(PrPickLog(line, "now", "a\n[1234 ms] EXCEPTION x\nb") == "a\n[1234 ms] EXCEPTION x\nb");
	assert(PrPickLog(line, "[1234 ms] EXCEPTION x", "old") == "[1234 ms] EXCEPTION x");
	assert(PrPickLog(line, "now", "old") == "now");   // found nowhere: the current one
	// HTTP request the console sends to the receiver (plain HTTP, port 80).
	const std::string req = PrBuildHttpPost("x360remap-reports.x360remap.workers.dev", "/report", "abc");
	assert(req == "POST /report HTTP/1.1\r\nHost: x360remap-reports.x360remap.workers.dev\r\n"
	              "Content-Type: text/plain; charset=utf-8\r\nContent-Length: 3\r\nConnection: close\r\n\r\nabc");
	assert(PrHttpStatus("HTTP/1.1 200 OK\r\n\r\nok 2026") == 200);
	assert(PrHttpStatus("HTTP/1.1 429 Too Many Requests\r\n") == 429);
	assert(PrHttpStatus("") == -1);
	assert(PrHttpStatus("garbage") == -1);
	assert(PrHttpStatus("HTTP/1.1 ") == -1);
	// Richer report (2026-12-03).
	const char* const keys[] = { "USB report", "Installed at" };
	const std::string lg = "[1] Installed at \"x\"\r\n[2] other\n[3] USB report: a\n[4] USB report: b\n";
	assert(PrPickLines(lg, keys, 2, 10) == "[1] Installed at \"x\"\n[3] USB report: a\n[4] USB report: b\n");
	assert(PrPickLines(lg, keys, 2, 2) == "[3] USB report: a\n[4] USB report: b\n");   // the last ones
	assert(PrPickLines("", keys, 2, 5).empty());
	assert(PrTail("a\nb\nc\n", 2) == "b\nc\n");
	assert(PrTail("a\nb", 5) == "a\nb\n");
	const std::string ini = "[Settings]\nplugin1 = no\n[Plugins]\r\nplugin1 = Usb:\\X360Remap.xex\n ; c\n  plugin2 = Hdd:\\xbdm.xex\nnohud = true\n[Paths]\nplugin3 = x\n";
	assert(PrLaunchIniPlugins(ini) == "plugin1 = Usb:\\X360Remap.xex\nplugin2 = Hdd:\\xbdm.xex\n");
	std::string rep;
	PrAddSection(rep, "map", "");
	PrAddSection(rep, "x", "a");
	assert(rep == "--- map ---\n(none)\n--- x ---\na\n");
	std::string big(70000, 'z');
	PrClamp(big, 65000);
	assert(big.size() <= 65000 && Has(big, "cut at the size limit"));
	std::string small = "abc";
	PrClamp(small, 65000);
	assert(small == "abc");
	// Health Check (2026-12-06).
	assert(PrPluginVersion("[6310ms] --- X360Remap plugin v1.4.2-pre-t1 (fork of hiddriver360) starting\r\n[1] x") == "1.4.2-pre-t1");
	assert(PrPluginVersion("[1] other\n[2] --- X360Remap plugin v1.4.1-pre starting\n") == "1.4.1-pre");
	assert(PrPluginVersion("no version here").empty() && PrPluginVersion("").empty());
	assert(PrChoices(0).empty());
	assert(PrChoices(PR_FREEZE | PR_MOUSE) == "freeze, mouse");
	assert(PrChoices(PR_OTHER) == "other");
	assert(PrChoices(0xFFFFFFFFu) == "freeze, reboot, mouse, keyboard, controller, wifi, other");
	// Player's description from the Xbox keyboard (UTF-16) to the report (UTF-8), and back.
	const unsigned short wE[] = { 'c', 0x00E9, ' ', 0x20AC, 0xD83D, 0xDE00, 0 };
	assert(PrUtf8FromUtf16(wE) == "c\xC3\xA9 \xE2\x82\xAC\xF0\x9F\x98\x80");
	assert(PrUtf8FromUtf16(0).empty());
	unsigned short back[16];
	assert(PrUtf16FromUtf8("Qu'est-ce qui s'est pass\xC3\xA9 ?", back, 16) == 15 && back[15] == 0);   // cut to fit
	assert(PrUtf16FromUtf8("pass\xC3\xA9", back, 16) == 5 && back[4] == 0x00E9 && back[5] == 0);
	assert(PrUtf16FromUtf8("\xE2\x82\xAC", back, 16) == 1 && back[0] == 0x20AC);
	// USB keyboard typing in the description field (HID usage codes, by position).
	assert(PrHidChar(0x04, false) == 'a' && PrHidChar(0x04, true) == 'q');   // key right of Caps Lock
	assert(PrHidChar(0x14, true) == 'a' && PrHidChar(0x1A, true) == 'z' && PrHidChar(0x1D, true) == 'w');
	assert(PrHidChar(0x10, true) == ',' && PrHidChar(0x33, true) == 'm' && PrHidChar(0x33, false) == ';');
	assert(PrHidChar(0x1E, true) == '1' && PrHidChar(0x27, false) == '0' && PrHidChar(0x59, false) == '1');
	assert(PrHidChar(0x2C, true) == ' ' && PrHidChar(0x37, false) == '.');
	assert(PrHidChar(0x2A, false) == 0 && PrHidChar(0x28, true) == 0 && PrHidChar(-1, false) == 0);   // Backspace, Enter, none
	// R4: PC-like typing from the plugin's key queue (code, modifiers).
	{
		int d = 0;
		const unsigned SH = 0x02, AG = 0x40, CTRL = 0x01;
		assert(PrKeyText(0x14, 0, true, d) == "a" && PrKeyText(0x14, SH, true, d) == "A" && PrKeyText(0x04, 0, false, d) == "a");
		assert(PrKeyText(0x1F, 0, true, d) == "\xC3\xA9" && PrKeyText(0x1F, SH, true, d) == "2" && PrKeyText(0x1F, AG, true, d) == "~");
		assert(PrKeyText(0x27, 0, true, d) == "\xC3\xA0" && PrKeyText(0x27, AG, true, d) == "@" && PrKeyText(0x27, 0x05, true, d) == "@");
		assert(PrKeyText(0x21, 0, true, d) == "'" && PrKeyText(0x10, 0, true, d) == "," && PrKeyText(0x10, SH, true, d) == "?");
		assert(PrKeyText(0x26, 0, true, d) == "\xC3\xA7" && PrKeyText(0x34, 0, true, d) == "\xC3\xB9" && PrKeyText(0x38, 0, true, d) == "!");
		assert(PrKeyText(0x1E, SH, false, d) == "!" && PrKeyText(0x34, SH, false, d) == "\"" && PrKeyText(0x37, 0, false, d) == ".");
		assert(PrKeyText(0x04, CTRL, false, d).empty() && PrKeyText(0x2A, 0, true, d).empty());   // Ctrl+A, Backspace
		assert(PrKeyText(0x5A, 0, true, d) == "2" && PrKeyText(0x2C, SH, true, d) == " ");
		// Dead keys: ^ then e = e circumflex, diaeresis then i, ^ then space = ^, ^ then t = ^t.
		assert(PrKeyText(0x2F, 0, true, d).empty() && d == 1 && PrKeyText(0x08, 0, true, d) == "\xC3\xAA" && d == 0);
		assert(PrKeyText(0x2F, SH, true, d).empty() && PrKeyText(0x2A, 0, true, d).empty() && d == 2);   // Backspace keeps it
		assert(PrKeyText(0x0C, 0, true, d) == "\xC3\xAF");
		assert(PrKeyText(0x2F, 0, true, d).empty() && PrKeyText(0x2C, 0, true, d) == "^");
		assert(PrKeyText(0x2F, 0, true, d).empty() && PrKeyText(0x17, 0, true, d) == "^t");
		assert(PrKeyText(0x2F, 0, false, d) == "[" && d == 0);   // QWERTY: no dead key
	}
	// reporter.txt from the Windows Studio -> header lines (2026-12-18)
	assert(PrReporterLines("name Sami\r\ngithub hb-agadir\r\n") == "Name: Sami\nGitHub: hb-agadir\n");
	assert(PrReporterLines("name \r\ngithub x\r\n") == "GitHub: x\n");
	assert(PrReporterLines("") == "");
	assert(PrReporterLines("name " + std::string(80, 'a')).size() == 6 + 48 + 1);
	printf("problem report OK\n");
	return 0;
}
