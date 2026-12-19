#include "studio_flow_win.h"

bool StudioAskPcDevices(int destination, bool consoleConnected, int devicesToAsk) {
    const bool console = destination == 1 || destination == 3;
    return console && consoleConnected && devicesToAsk > 0;
}

int StudioStartTab(int destination) { return destination == 2 ? 5 : 0; }

bool StudioShowWelcome(int destination) { return destination < 1 || destination > 3; }

bool StudioListPcDevice(int destination, int answer) { return answer == 1 || destination == 2 || destination == 3; }

bool StudioAskShare(int shareLines, bool welcomeShown, bool offline) { return shareLines == 0 && !welcomeShown && !offline; }

bool StudioAutoWizard(int destination, bool noConsoleAddress) { return noConsoleAddress && (destination == 1 || destination == 3); }
