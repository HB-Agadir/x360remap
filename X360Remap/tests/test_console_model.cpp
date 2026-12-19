// cl /nologo /EHsc tests\test_console_model.cpp && test_console_model.exe
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../console_model.h"

int main() {
	// Program types from smc360 docs/versions.md.
	assert(!strcmp(ConsoleBoardName(0x12), "Xenon") && !strcmp(ConsoleBoardName(0x13), "Xenon"));
	assert(!strcmp(ConsoleBoardName(0x21), "Zephyr"));
	assert(!strcmp(ConsoleBoardName(0x31), "Falcon"));
	assert(!strcmp(ConsoleBoardName(0x41), "Jasper"));   // Free60's example reply 12 41 02 03
	assert(!strcmp(ConsoleBoardName(0x51), "Trinity"));
	assert(!strcmp(ConsoleBoardName(0x62), "Corona"));
	assert(!strcmp(ConsoleBoardName(0x71), "Winchester"));
	assert(!strcmp(ConsoleBoardName(0x00), "unknown") && !strcmp(ConsoleBoardName(0xFF), "unknown"));
	assert(!strcmp(ConsoleFamily(0x41), "Fat") && !strcmp(ConsoleFamily(0x12), "Fat"));
	assert(!strcmp(ConsoleFamily(0x51), "Slim") && !strcmp(ConsoleFamily(0x62), "Slim"));
	assert(!strcmp(ConsoleFamily(0x71), "E"));
	assert(!strcmp(ConsoleFamily(0x00), "unknown"));
	printf("test_console_model: all passed\n");
	return 0;
}
