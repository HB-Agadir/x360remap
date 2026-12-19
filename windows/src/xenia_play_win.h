#pragma once
// "Play in Xenia" of the Direct aim page (stage 2, 2026-11-23), on its own thread like
// the camera search: installs the X360Remap pad next to Xenia, starts Xenia with
// --hid=xinput and the game (or takes the Xenia already running), waits for the game,
// then runs direct mouse aim with the engine of Xenia Camera Finder (play.cpp).
#include <stdint.h>
#include <string>

enum PlayJobState { PLAYJOB_IDLE, PLAYJOB_STARTING, PLAYJOB_WAITING, PLAYJOB_PLAYING, PLAYJOB_ENDED, PLAYJOB_FAILED };
enum PlayJobError {
    PLAYERR_NONE,
    PLAYERR_NO_XENIA,      // no Xenia chosen, or the file is gone
    PLAYERR_LAUNCH,        // Xenia did not start, or closed while we waited
    PLAYERR_PAD,           // the pad could not be written next to Xenia (note = why)
    PLAYERR_TIMEOUT,       // no game after two minutes
    PLAYERR_OTHER_GAME     // Xenia runs another game (runningTitle)
};

struct PlayJobView {
    PlayJobState state = PLAYJOB_IDLE;
    PlayJobError error = PLAYERR_NONE;
    std::string note;
    std::string gameName;          // from the Xenia window title once the game runs
    uint32_t runningTitle = 0;
    bool attachedOnly = false;     // Xenia was already running: not started by us
    std::string xeniaDir;          // folder of the Xenia in use (the pad profile is written there)
    bool hasCamera = false;        // a line for this game version: direct aim
    bool gimx = false;             // no camera: the mouse stick uses GIMX (else Classic)
    bool padLoaded = false;        // the X360Remap pad is in the Xenia process
    bool aimOn = true, resolved = false, invert = false;
    int sens = 10000;
};

// titleId 0 = unknown (an XBLA package, a file that could not be read): the game Xenia
// runs is taken. The camera line is picked once the game runs, among the learned lines
// of the working copy and the built-in ones (title, build and version must match).
// padProfile: x360remap_pad_profile.txt built by BuildPadProfile on the UI thread, written next
// to the Xenia in use before the game starts. mouse: the game profile's mouse settings, resolved
// on the UI thread; with no camera known the mouse plays as the right stick with them (Classic or
// GIMX), through the X360Remap pad (2026-12-09).
struct EffectiveMouseSettings;
void XeniaPlayStart(const std::string& xeniaExe, const std::string& gamePath, uint32_t titleId, const std::string& padProfile,
                    const EffectiveMouseSettings& mouse);
void XeniaPlayStop();
bool XeniaPlayBusy();              // starting, waiting or playing
PlayJobView XeniaPlayView();
void XeniaPlayDemo(const char* which);   // --open=play-waiting|playing|nocamera|failed (screenshots)
void XeniaPlayShutdown();               // at exit: stop and wait up to 5 s
// F5/F6/F7 while direct aim plays (2026-12-13): the new values for the game profile, taken once
// by the UI thread, which saves them in X360Remap.json. False when nothing changed.
bool XeniaPlayTakeAim(uint32_t& titleId, int32_t& sens, bool& invert);
