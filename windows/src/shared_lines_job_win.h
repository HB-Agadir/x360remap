#pragma once
// Shared camera lines: the background talk with the Worker and what the UI reads.
// Spec: docs/superpowers/specs/2026-12-16-shared-camera-lines-design.md
#include <stdint.h>
#include <string>
#include <vector>
#include "shared_lines_win.h"

const char* const kSharedUrl = "https://x360remap-reports.x360remap.workers.dev/cam";

// Sends happen only with settings.ini share_lines=1 (the player said yes), fetches only once the
// question was answered. All functions here run on the UI thread, which owns the settings.
void SharedLinesWorks(SharedPlatform p, const std::string& key);   // queue a "works" send
void SharedLinesWant(uint32_t titleId);                             // queue a fetch (both platforms) unless fresh
// Cached answer for a game (empty if never fetched); fresh = fetched in the last 24 h.
std::vector<SharedEntry> SharedLinesFor(uint32_t titleId, SharedPlatform p, bool* fresh);
bool SharedTried(SharedPlatform p, const std::string& key);
bool SharedWorked(SharedPlatform p, const std::string& key);
// The player's own line that Essayer replaced for this build, "" if none; SharedLinesBack puts it back.
std::string SharedKeptLine(SharedPlatform p, const std::string& sharedKey);
bool SharedLinesBack(SharedPlatform p, uint32_t titleId, const std::string& keptLine, std::string& err);
// Installs a shared line now (Essayer): never sent back as the player's own "found".
bool SharedLinesTry(SharedPlatform p, uint32_t titleId, const SharedEntry& e, std::string& err);
// UI thread, once per frame: sends the player's new lines, installs confirmed ones from finished fetches.
void SharedLinesPump();
void SharedLinesShutdown();
// --no-connect (tests, screenshots): nothing is sent or fetched, so a test run never counts as a player.
void SharedLinesSetOffline(bool offline);
bool SharedLinesOffline();
