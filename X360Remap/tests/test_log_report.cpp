// cl /nologo /EHsc tests\test_log_report.cpp && test_log_report.exe
#include <assert.h>
#include <stdio.h>
#include "../log_report.h"

static void Expect(const char* line, bool want) {
	if (LogLineIsProblem(line) != want) { printf("%s: want %d\n", line, (int)want); assert(0); }
}

int main() {
	// Real problem lines written by main.cpp: each one is a bug a tester should report.
	Expect("EXCEPTION polling thread: phase=3 code=c0000005 - caught, thread keeps running", true);
	Expect("Camera search: EXCEPTION c0000005 - stopped", true);
	Expect("EXCEPTION WriteStatusFile: code=c0000005 - ignored", true);
	Expect("X360Remap.json changed but failed to load (syntax error, or read during a write) - previous mappings kept (failure 2)", true);
	Expect("Init stage 2: control transfer failed (c0000001) for VID:045e PID:028e - giving up", true);
	Expect("Boot device VID:046d PID:c077 - interrupt endpoint failed c0000001", true);
	Expect("Boot device VID:046d PID:c077 - control endpoint failed c0000001", true);
	Expect("Failed to parse HID descriptor: error 4", true);
	Expect("FAILED quick bind (target index 2, titleId=4156081c)", true);

	// Normal lines, including ones that look alarming: no report.
	Expect("Unknown controller VID:1234 PID:5678 - kept, the controller assistant will start", false);
	Expect("Failed to load HDD:\\X360RemapStudio\\X360Remap.json (doesn't exist yet, or syntax error)", false);
	Expect("X360Remap.json readable after boot - settings loaded, no notification (boot read failed: storage not ready yet)", false);
	Expect("Heartbeat polling: alive (phase=2, max phase=3, titleId=fffe07d1, USB error stops=0)", false);
	Expect("Direct aim: MW2 not recognized - [82000000] = 00000000", false);
	Expect("", false);
	Expect(0, false);
	printf("log report OK\n");
	return 0;
}
