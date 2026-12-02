#pragma once
// Problem report, step 1 (2026-11-30): which plugin log lines are real problems a
// tester should send us. Called from FileLog (USB callbacks included), so it stays
// plain strstr: no allocation, no lock. The console Studio uses it too.
#include <string.h>

inline bool LogLineIsProblem(const char* line) {
	if (!line) return false;
	// "Failed to load ... (doesn't exist yet" is the normal first boot, and an unknown
	// controller starts the assistant: neither is listed here.
	static const char* const kMarkers[] = {
		"EXCEPTION",
		"failed to load (syntax error",
		"control transfer failed",
		"endpoint failed",
		"Failed to parse HID descriptor",
		"FAILED quick bind",
	};
	for (size_t i = 0; i < sizeof(kMarkers) / sizeof(kMarkers[0]); i++)
		if (strstr(line, kMarkers[i])) return true;
	return false;
}
