#pragma once
// Direct aim page of the Windows Studio (tab 5, stage 2, 2026-11-23): choose Xenia,
// pick one of its games, Play in Xenia (pad + launch + direct mouse aim), Find the
// camera, Send to the console. See aim_page_win.cpp.
// Since 2026-12-09 the Games page (games_page_win.cpp) uses its parts instead of the page.
#include <stdint.h>
#include <string>
#include <vector>

void DrawAimPageWin(float w, float h, int& tab);
// --open=aim-consent (screenshots): the question asked before the first Play.
void AimPageShowPadConsent();
// Called every frame (any page): keeps the pad profile in step with X360Remap.json while playing.
void AimPageTick();

// --- Games page -----------------------------------------------------------------------
// status: 0 Title ID unknown, 1 no camera yet, 2 camera found on this PC, 3 built into the plugin.
struct AimGameInfo { std::string path, name; uint32_t titleId = 0; int status = 0; };
// The games of this PC: Xenia's recent games, the games added by hand and the game folders.
const std::vector<AimGameInfo>& AimPageGames();
void AimPageSelect(const std::string& path);                     // the game the card shows
struct AimPlayInfo {
    bool busy = false, askPad = false, foreignPad = false, noXenia = false, playingNoCamera = false;
    std::string jobText;          // session state ("Playing...", how the last one ended), empty when idle
    unsigned    jobColor = 0;
};
AimPlayInfo AimPageInfo();
void AimPagePlay();                                              // the selected game: Xenia, pad question, launch
void AimPageAnswerPad(bool yes);                                 // the question asked before the first Play
void AimPageStop();
void AimPageFind(uint32_t titleId, const std::string& name);
void AimPageDrawXeniaLine(float x, float y, float w);            // which Xenia (change it) and the keys in game
void AimPageAddFolder();                                         // pick a folder, scanned from then on
struct AimFolder { std::string path; int games = 0; };           // games found in it at the last scan
std::vector<AimFolder> AimPageFolders();
void AimPageRemoveFolder(const std::string& path);               // the files stay, the folder is no longer scanned
void AimPageRescan();                                            // games copied in since: scan the folders again
bool AimPageScanning(int* done, int* total);                     // a scan runs: files read so far, of total (total 0 = still listing)
