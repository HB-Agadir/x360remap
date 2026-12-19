#pragma once
// Start of the Studio (HB 2026-11-23, studio bridge step 1): "where do you want to play?"
// destination: 0 not chosen yet, 1 console, 2 Xenia, 3 both (settings.ini "destination").

// The "devices plugged into this PC" question is only for the console path, and only
// once the console answers (it compares the PC's devices with the console's).
bool StudioAskPcDevices(int destination, bool consoleConnected, int devicesToAsk);
// Page opened after the choice: Keyboard & mouse (0) for the console, Direct aim (5) for Xenia.
int StudioStartTab(int destination);
bool StudioShowWelcome(int destination);
// A keyboard / mouse of this PC on the Keyboard & mouse page. answer: 1 "same as on the
// console", 0 "no", -1 not asked. Xenia plays with this PC's devices: always listed then.
bool StudioListPcDevice(int destination, int answer);
// The console install wizard opens on its own only on a console path that has no address yet.
bool StudioAutoWizard(int destination, bool noConsoleAddress);
// "Share the camera lines you find?" (settings.ini share_lines: 0 not asked, 1 yes, 2 no): once,
// after the welcome page. offline = tests and screenshots, which never send anything.
bool StudioAskShare(int shareLines, bool welcomeShown, bool offline);
