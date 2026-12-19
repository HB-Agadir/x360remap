#pragma once
// Shared camera lines (spec: docs/superpowers/specs/2026-12-16-shared-camera-lines-design.md).
// Pure logic: line identity, the server's answers, what to install. No UI, no network here.
#include <stdint.h>
#include <set>
#include <string>
#include <vector>

struct LearnedCamera;

const int kConfirmPlayers = 5;   // a line is confirmed once this many different players have it
enum SharedPlatform { SHARED_XENIA = 0, SHARED_CONSOLE = 1 };
const char* SharedPlatformName(SharedPlatform p);   // "xenia" / "console"

// Same game AND same build (the plugin's SaveLearnedCamera rule).
bool CamSameBuild(const LearnedCamera& a, const LearnedCamera& b);

// key = the line as CamFormatLine writes it with no name: the same line under another
// name or with other spacing has the same key. False for comments, empty or bad lines.
bool SharedLineKey(const std::string& line, std::string& key, std::string& name, uint32_t& titleId);

struct SharedEntry { int players; std::string key, name; };
// The Worker's GET /cam answer: "ok" then "<players> <key> | <name>" lines. Anything else: empty.
std::vector<SharedEntry> ParseSharedAnswer(const std::string& body);
// The Worker's POST /cam body.
std::string SharedPostBody(SharedPlatform p, const std::string& id, bool works, const std::string& key, const std::string& name);
// Confirmed lines of `shared` to add to `local` (lines of a camera file): none whose build
// already has a line in local, one per build (the most players), as "key name" lines.
std::vector<std::string> SharedToInstall(const std::vector<std::string>& local, const std::vector<SharedEntry>& shared);

// Keys of the lines the Studio's Camera Finder found, from camera_finder_log.txt ("RESULT: <line>").
std::vector<std::string> XeniaFindsFromLog(const std::string& logText);
// Moves the lines of `console` whose key is in `finds` to `xenia` (appended unless already there).
// Returns how many left the console list.
int MigrateXeniaFinds(std::vector<std::string>& console, std::vector<std::string>& xenia, const std::vector<std::string>& finds);

// State file (DataDir()\shared_lines.txt): "id <hex>", "sent|tried|worked <platform> <key>".
struct SharedState { std::string id; std::set<std::string> sent, tried, worked, kept; };   // "<platform> <key>"; kept: "<platform> <line>"
void SharedMark(std::set<std::string>& set, SharedPlatform p, const std::string& key);
bool SharedHas(const std::set<std::string>& set, SharedPlatform p, const std::string& key);
SharedState ParseSharedState(const std::string& text);
std::string FormatSharedState(const SharedState& s);
// A "found" is sent once per line and platform, a "works" once more.
bool SharedShouldSend(const SharedState& s, SharedPlatform p, const std::string& key, bool works);

// Cache of the Worker's answers (CacheFile("shared_cam_cache.txt")):
// "game <TITLE> <platform> <unix time>" then that game's "<players> <key> | <name>" lines.
struct SharedCacheGame { uint32_t title = 0; SharedPlatform platform = SHARED_XENIA; uint64_t when = 0; std::vector<SharedEntry> entries; };
std::vector<SharedCacheGame> ParseSharedCache(const std::string& text);
std::string FormatSharedCache(const std::vector<SharedCacheGame>& games);
bool SharedCacheFresh(uint64_t when, uint64_t now);   // fetched less than a day ago

// The player's own line that a shared one replaced (Essayer): kept to put it back (review 2026-12-17).
void SharedKeep(SharedState& s, SharedPlatform p, const std::string& line);
std::string SharedKeptFor(const SharedState& s, SharedPlatform p, const LearnedCamera& build);   // "" if none

// Lines of both files to send as the player's own: a console line also in the Xenia file is a
// Xenia line brought back by Receive, not a console find.
struct SharedOwn { SharedPlatform platform; std::string key, name; };
std::vector<SharedOwn> SharedOwnLines(const std::vector<std::string>& console, const std::vector<std::string>& xenia);

// What the game page shows for a platform's best shared line.
enum SharedRow { ROW_MINE, ROW_MINE_CONFIRMED, ROW_OTHER_EXISTS, ROW_CONFIRMED, ROW_TEST_TRY, ROW_TEST_WORKS, ROW_TEST_DONE };
// matchesLocal: the line is in the player's file; tried: it got there through Essayer.
SharedRow SharedRowFor(bool matchesLocal, bool tried, bool worked, int players, bool otherSameBuild);
