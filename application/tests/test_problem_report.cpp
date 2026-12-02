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
	printf("problem report OK\n");
	return 0;
}
