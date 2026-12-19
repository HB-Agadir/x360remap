// cl /nologo /EHsc tests\test_usb_zone.cpp && test_usb_zone.exe
#include <assert.h>
#include <stdio.h>
#include "../usb_zone.h"

int main() {
	const char* names = "# X360Remap USB port names\r\n3:1 front-left\r\n2:0 rear-1\r\n2:3 rear-2\r\n2:2 occupied\r\n";
	assert(UzZoneFromNames(names, 3, 1) == UZ_FRONT);
	assert(UzZoneFromNames(names, 2, 3) == UZ_REAR);
	assert(UzZoneFromNames(names, 2, 2) == UZ_UNKNOWN);   // occupied: no zone
	assert(UzZoneFromNames(names, 3, 0) == UZ_UNKNOWN);   // not in the file
	assert(UzZoneFromNames("", 3, 1) == UZ_UNKNOWN && UzZoneFromNames(0, 3, 1) == UZ_UNKNOWN);
	// Trinity table, names win.
	assert(UzZoneFromBoard(0x51, 3) == UZ_FRONT && UzZoneFromBoard(0x51, 2) == UZ_REAR && UzZoneFromBoard(0x51, 1) == UZ_UNKNOWN);
	assert(UzZoneFromBoard(0x62, 3) == UZ_UNKNOWN);   // Corona: no report yet
	assert(UzZone("2:2 rear-1\n", 0x51, 3, 2) == UZ_FRONT);   // not named: board
	assert(UzZone("3:2 rear-1\n", 0x51, 3, 2) == UZ_REAR);    // named: names
	assert(UzZone("", 0x62, 3, 0) == UZ_UNKNOWN);

	// Second set: a mouse where a mouse plays (other plug); a dongle's two interfaces are one set.
	UzMember dongleMouse[1] = { { 0x10000005, 25, true, false } };
	assert(UzIsSecondSet(dongleMouse, 1, 0x10000005, 24, true, false));
	assert(!UzIsSecondSet(dongleMouse, 1, 0x10000005, 25, false, true));   // its keyboard interface
	assert(!UzIsSecondSet(dongleMouse, 1, 0x10000005, 24, false, true));   // HB: dongle with a mouse only + a keyboard
	UzMember dongle[2] = { { 0x10000005, 25, true, false }, { 0x10000005, 25, false, true } };
	assert(UzIsSecondSet(dongle, 2, 0x10000005, 16, false, true));         // a second keyboard: hint
	assert(!UzIsSecondSet(dongle, 2, 0x10000006, 16, true, false));        // other player: none
	assert(!UzIsSecondSet(0, 0, 0x10000005, 16, true, false));
	// Gesture: shares its player with another plug -> new player.
	assert(UzToggleTarget(dongle, 2, 0x10000005, 16) == -1);
	// Plays alone (its dongle sibling only) -> back with the other keyboard / mouse.
	UzMember two[2] = { { 0x10000007, 16, false, true }, { 0x10000005, 25, true, false } };
	assert(UzToggleTarget(two, 2, 0x10000007, 16) == 0x10000005);
	// Nobody else at all -> nothing.
	UzMember sib[1] = { { 0x10000005, 25, false, true } };
	assert(UzToggleTarget(sib, 1, 0x10000005, 25) == -2);
	// Port not known yet: any other member of its player counts as another plug.
	assert(UzToggleTarget(sib, 1, 0x10000005, -1) == -1);
	printf("test_usb_zone: all passed\n");
	return 0;
}
