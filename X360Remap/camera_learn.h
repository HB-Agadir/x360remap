#pragma once
#include <stddef.h>
#include <stdint.h>

// --- Camera auto-detection for direct aim (v1.2.1, 2026-10-03) -------------
//
// What HB did by hand with Xenia + Cheat Engine, done by the plugin itself:
// the plugin already drives the right stick, so it can turn the camera by a
// known amount and watch which floats in the game's memory follow.
//
//   - push the stick right  -> the yaw changes by some amount d (sign s)
//   - push it left          -> it changes by about -d
//   - leave it alone        -> it does not move
//
// Anything that passes all three, several times in a row, is a camera angle.
//
// This file is PURE LOGIC: no Xbox API, no hardware access. The console side
// (reading memory, injecting the stick, timing, notifications) lives in
// main.cpp. Everything here is compiled and run for real with g++
// (X360Remap/tests/test_camera_learn.cpp) against a simulated game.

// ---------------------------------------------------------------------------
// Candidates
// ---------------------------------------------------------------------------

struct CamCandidate {
	uint32_t addr;        // address of the float in game memory
	float    last;        // last value read
	float    firstDelta;  // change seen on the first "positive" push (signed)
	int8_t   sign;        // sign of firstDelta: +1 / -1
	uint8_t  hits;        // signed tests passed
	uint8_t  persistent;  // 1 = a value written here is kept by the game
	uint8_t  followers;   // other candidates that followed a write here (master test)
	uint8_t  springs;     // 1 = went back by itself after a push (keep test): ranked last, not dropped
	float    minSeen;     // smallest / biggest value read during the whole search (unit guess)
	float    maxSeen;
};

struct CamLearnLimits {
	float minDelta;   // smallest change accepted for a stick push (radians games: ~0.05)
	float maxDelta;   // biggest change accepted (after wrap correction)
	float maxAbs;     // values beyond this are not angles
	float ratioMin;   // |reverse delta| / |first delta| must be within [ratioMin, ratioMax]
	float ratioMax;
	float idleTol;    // relative tolerance while the stick is centred
};

// Default limits, tuned for degree- and radian-based engines alike.
CamLearnLimits CamDefaultLimits();

// true if v can be a camera angle at all (finite, not tiny-denormal, |v| <= maxAbs).
bool CamPlausibleValue(float v, const CamLearnLimits& lim);

// after - before, corrected for a wrap at +-180 / 0..360 (degrees) or
// +-pi / 0..2pi (radians) when both values are inside such a range.
float CamAngleDelta(float before, float after);

// Step 1 - first positive push over one block of memory.
// before[i] / after[i] are the floats at baseAddr + 4*i before and after the
// push. Appends every word that changed by a plausible amount to out[],
// starting at out[count]. Returns the new count (never above cap).
size_t CamCollect(const float* before, const float* after, size_t words, uint32_t baseAddr,
                  const CamLearnLimits& lim, CamCandidate* out, size_t count, size_t cap);

// Filtering steps. now[i] is the value of c[i] read just after the step.
// expect = +1 : same push as the first one (must move like firstDelta)
// expect = -1 : opposite push (must move the other way, similar amount)
// expect =  0 : stick centred (must not move)
// Keeps the survivors at the front, updates last / hits, returns their count.
size_t CamFilter(CamCandidate* c, size_t n, const float* now, int expect, const CamLearnLimits& lim);

// Give a "first push" to candidates created without CamCollect (e.g. the
// neighbours of the yaw, tested as pitch). Sets sign / firstDelta from
// now - last, drops those that did not move plausibly. Returns survivors.
size_t CamEstablish(CamCandidate* c, size_t n, const float* now, const CamLearnLimits& lim);

// "Keep" test (2026-11-19, Rogue Warrior). Some values follow the stick and
// pass every test above, yet the game brings them back by itself once the
// stick is released: in Rogue Warrior a bone of the player's body (a
// quaternion going back to 0.505), probably driven by its look smoothing
// (BodyRig.TurnIdleTime 0.2 s, LookSmoothingMaxVelocity pi/2). The camera
// angle keeps its new value. So: one push, then a long rest, stick centred.
// c[i].last = value before the push, pushed[i] = at the end of the push,
// settled[i] = after the rest; expect = +1 / -1 as in CamFilter. A survivor
// moved the expected way during the push and still holds at least half of
// that movement after the rest (more is fine: smoothing). Keeps the
// survivors at the front (last = settled), returns their count.
const unsigned int CAM_KEEP_PUSH_MS = 220;
const unsigned int CAM_KEEP_REST_MS = 1500;
size_t CamFilterKeeps(CamCandidate* c, size_t n, const float* pushed, const float* settled, int expect,
                      const CamLearnLimits& lim);
// Same rule, but nothing is dropped (A3, 2026-12-07): a value that fails gets springs = 1
// and CamRank puts it last. Many games recentre the view by themselves (vertical
// back to the horizon): dropping those emptied the search. Returns how many passed.
size_t CamMarkKeeps(CamCandidate* c, size_t n, const float* pushed, const float* settled, int expect,
                    const CamLearnLimits& lim);

// Persistence test: the plugin wrote 'written' (= value + firstDelta) and
// read 'readBack' a few frames later with the stick centred. true if the game
// kept it (a master value), false if it was rewritten from somewhere else (a
// render copy). Wrap-aware, so a write across +-180 / +-pi still counts.
bool CamPersistent(float written, float readBack, float firstDelta);

// Propagation test: after writing +written into one candidate, did ANOTHER
// candidate move by about the same amount (same sign)? If so, the game
// consumed our write: the written candidate is the master the camera uses,
// the other one a copy computed from it. 'before' / 'after' = values of the
// other candidate around the write.
bool CamFollowsWrite(float before, float after, float written);

// Best candidates first: most followers (the game used our write), then
// persistent ones, then most hits, then the one whose
// movement is closest to the median of all candidates (copies of the camera
// for weapons / models usually move differently).
void CamRank(CamCandidate* c, size_t n);

// Lessons from the PC tool (Xenia Camera Finder, MW3 2026-10-08):
//
// 1. The same physical memory is visible at several guest addresses
//    (0xA0000000 / 0xC0000000 / 0xE0000000 windows, the last one shifted by
//    0x1000): one value showed up 2-3 times. CamDedupeViews keeps one copy.
size_t CamDedupeViews(CamCandidate* c, size_t n);
// 2. The real camera angle is usually ALONE with its movement, while the
//    copies the game recomputes from it come in crowds (MW3: thousands of
//    values moving by exactly 0.247 - radians copies - and ONE value moving
//    by 11.168, the real angle in degrees, ranked #87 of 5995 this way and
//    far beyond the tested ones before). CamRankByRarity: rarest movement
//    first, bigger movement first among equals.
void CamRankByRarity(CamCandidate* c, size_t n);
// Signed distance from 'from' to 'to', seen through the same memory window:
// Metro 2033 (2026-10-08) gave yaw D71882C4 and pitch B71882C0 - the SAME
// object (pitch = yaw - 4) found through two different windows. A plain
// subtraction gave -0x20000004 and the pitch was dropped from the saved line.
int32_t CamViewDistance(uint32_t from, uint32_t to);

enum CamUnit { CAM_UNIT_DEGREES = 0, CAM_UNIT_RADIANS = 1 };

// Screen check (Camera Finder on PC, the plugin since 2026-11-20): grey
// pictures of n pixels (0..255). CamGreyDiff = mean absolute difference.
// CamScreenVerdict, from the change between two still pictures (noise), after
// a write into the candidate (turned) and after writing it back (back):
// 1 = the view turned, 0 = it did not, -1 = cannot tell. Thresholds from the
// Metro log (2026-10-08): the real camera gave 6.1 / 5.8 with noise 2.1 / 0.9.
float CamGreyDiff(const uint8_t* a, const uint8_t* b, size_t n);
// A look up / down angle never goes past straight up or down: within +-90
// deg (or +-1.6 rad). Rogue Warrior (2026-11-20, HB): the screen check took a
// value that moved the player forward / back for the vertical - the picture
// changes too, but a position is not bound like that.
bool  CamPitchInRange(float v, CamUnit unit);
int   CamScreenVerdict(float noise, float turned, float back);
// When no candidate passes CamScreenVerdict: the one whose picture change stands out from
// all the others. excess[i] = turned - noise, backExcess[i] = back - noise (grey levels).
// Metro 2033 log (2026-11-22, HB: "F12 finds nothing"): with one front buffer read while
// the next frame is resolved into it, noise was 2.8-2.9 and the real yaw / pitch turned
// only 1.0-1.25 above it, every other candidate 0.0-0.14. Returns its index, -1 if none.
int   CamScreenStandout(const float* excess, const float* backExcess, size_t n);
// The largest of v[0..n) leaving out index skip, 0 when there is none.
float CamSecondBest(const float* v, size_t n, int skip);

// Unit guess from a typical change produced by a short full-stick push:
// big changes = degrees, small = radians.
CamUnit CamGuessUnit(float typicalAbsDelta);
// Unit guess that also uses the values seen during the search (Metro 2033, 2026-11-22:
// a degree game turning slowly was saved as radians, so the mouse barely moved it).
// In order: a vertical beyond 1.75 = degrees; a move >= 3.0 = degrees; values beyond
// 6.4 (or spread over more than 6.4) with a move >= 0.75 = degrees; else radians.
// *fromSpeedOnly (may be null) = true when nothing pointed to degrees (radians by default).
CamUnit CamGuessUnitSeen(const CamCandidate& c, bool isPitch, float typicalAbsDelta, bool* fromSpeedOnly);

// ---------------------------------------------------------------------------
// Learned cameras (camera_addresses.txt, one line per game version)
// ---------------------------------------------------------------------------

struct CamRange { uint32_t start; uint32_t size; };

struct LearnedCamera {
	uint32_t titleId;
	uint32_t timeStamp;   // build identity: the executable's TimeDateStamp...
	uint32_t imageSize;   // ...and its image size (a title update changes both)
	uint8_t  levels;      // 0 = fixed addresses, 1 = [base] + yawAddr, 2 = [[base] + off1] + yawAddr
	int8_t   signX;       // sign of the yaw change when the stick goes RIGHT
	int8_t   signY;       // sign of the pitch change when the stick goes UP
	uint8_t  unit;        // CamUnit
	uint32_t base;        // levels >= 1: fixed address holding the first pointer
	uint32_t off1;        // levels == 2: offset added to [base] to reach the second pointer
	uint32_t yawAddr;     // levels 0: address; levels >= 1: offset from the last pointer
	uint32_t pitchAddr;   // levels 0: address (0 = none); levels >= 1: signed distance
	                      // from the yaw (0 = none: vertical stays on the stick)
	char     name[40];    // free text, shown in notifications / shared files
	uint32_t version;     // v3 lines: executable version (packed like the XEX
	                      // header: major 4 bits, minor 4, build 16, qfe 8),
	                      // used when timeStamp is 0; 0 = any version
	// v4 lines (2026-11-20, Rogue Warrior: the pitch is in another object, MB away
	// from the yaw): the pitch has its own path. pitchMode 1 = pitchLevels /
	// pitchBase / pitchOff1 / pitchAddr work like levels / base / off1 / yawAddr.
	// A v4 line may have no yaw at all (levels 0, yawAddr 0): vertical only.
	uint8_t  pitchMode;
	uint8_t  pitchLevels;
	uint32_t pitchBase;
	uint32_t pitchOff1;
};

// Text lines, easy to read and to share. Fixed addresses (old format, still read):
// "415608CB 4E6F2A10 01A40000 82743CBC 82743CB8 -1 -1 deg Modern Warfare 3 (solo)"
// With pointers (v2):
// "v2 415608CB 4E6F2A10 01A40000 1 826E0A80 00000000 000035F4 FFFFFFFC -1 -1 deg MW3 (multi)"
// Imported / version-keyed (v3, 2026-10-08): matched on Title ID + executable
// version instead of the build stamp ("*" = any version), like Xenia
// Mousehook does - lets known cameras be shared without a stamp:
// "v3 555307DC 0.0.0.1 1 829138B8 00000000 000003AC FFFFFFF8 -1 -1 deg Far Cry"
// Own pitch path (v4, 2026-11-20): yaw path, then pitch path (levels base off1 offset).
// "v4 425307D3 4AD9EB64 00000000 1 8272E540 00000000 00003B40 1 82871234 00000000 000006D4 1 -1 rad RW"
// Returns the number of characters written (0 on error).
int  CamFormatLine(const LearnedCamera& e, char* out, size_t outSize);
// Parses one line. Lines starting with '#' or empty lines return false.
bool CamParseLine(const char* line, LearnedCamera* out);

// "0.0.80.1" -> packed version; "1.0" -> 1.0.0.0; "*" or "" -> 0 (any).
uint32_t CamParseVersion(const char* s);
void     CamFormatVersion(uint32_t v, char* out, size_t outSize);

// Does this line apply to the running executable?
// Build stamp lines: same title + stamp (+ image size unless 0).
// Version lines (stamp 0): same title + version (or any version).
bool CamMatches(const LearnedCamera& e, uint32_t titleId, uint32_t stamp, uint32_t imageSize, uint32_t version);

// Cameras known in advance (camera_known.cpp): found with Xenia Camera
// Finder, or imported from Xenia Mousehook (BSD license, see that file).
extern const char* const kCamKnownLines[];
extern const size_t kCamKnownCount;

// Reads a 32-bit word of game memory; false if the address is not readable.
typedef bool (*CamRead32)(uint32_t addr, uint32_t* out, void* ctx);

// Current addresses of the yaw / pitch (0 = none or not reachable). Follows
// the pointers for levels >= 1. false if neither axis can be reached (menus,
// loading screens: the mouse then stays on the stick). A v4 line can give a
// pitch without a yaw: callers check each address.
bool CamResolve(const LearnedCamera& e, CamRead32 read, void* ctx, uint32_t* yaw, uint32_t* pitch);

// Pointer stability (2026-11-19, Rogue Warrior crash). A path can go through
// a pointer the game moves from object to object: [8289EAF8] held 40C680D0,
// then 43DEA050 a moment later. Every object it reaches holds plausible
// floats, so the angle check of the plugin cannot see it, and writing there
// crashed the game.
//
// Search side: the paths found are resolved again and again for a while
// (CAM_PATH_ROUNDS, wait(CAM_PATH_EVERY_MS) between two rounds); only those
// that led to 'yaw' every time are kept, at the front, in their order.
// Returns their count, 0 if wait() said stop.
typedef bool (*CamWait)(unsigned int ms, void* ctx);
const int          CAM_PATH_ROUNDS = 100;
const unsigned int CAM_PATH_EVERY_MS = 20;   // x 100 rounds: 2 s
size_t CamKeepStablePaths(LearnedCamera* paths, size_t n, uint32_t yaw, int rounds, unsigned int everyMs,
                          CamRead32 read, CamWait wait, void* ctx);

// Plugin side: fed from the polling thread, out of step with the game's
// frames, CamStability gives the yaw address that is safe to write: the same
// one for CAM_STABLE_MS. A pointer that went straight from one object to
// another CAM_FLAKY_CHANGES times within CAM_FLAKY_MS makes the line flaky:
// never safe again until CamStabilityReset (game change). A null pointer
// (menus, loading screens) is not a change, the next object just waits
// CAM_STABLE_MS again.
const unsigned int CAM_STABLE_MS = 1000;
const unsigned int CAM_FLAKY_CHANGES = 4;
const unsigned int CAM_FLAKY_MS = 2000;
struct CamStability {
	uint32_t addr;                          // address of the last sample, 0 = none
	uint32_t since;                         // tick of the first sample with that address
	uint32_t changeAt[CAM_FLAKY_CHANGES];   // ticks of the last direct changes (ring)
	uint32_t changes;                       // direct changes seen
	uint8_t  flaky;
};
void     CamStabilityReset(CamStability* s);
// One sample: addr = resolved yaw address, 0 = not resolvable. Returns the
// address safe to write right now, 0 if none.
uint32_t CamStabilityFeed(CamStability* s, uint32_t addr, uint32_t now);

// Pointer search: every word of the block (words[i] at blockAddr + 4*i) whose
// value v satisfies target - maxOff <= v <= target is a pointer to the object
// that contains target. Appends (location, value) pairs, returns the new count.
struct CamPointerHit { uint32_t loc; uint32_t value; };
size_t CamFindPointers(const uint32_t* words, size_t n, uint32_t blockAddr, uint32_t target, uint32_t maxOff,
                       CamPointerHit* out, size_t count, size_t cap);
// Same, against many targets at once (sorted ascending): returns, for each
// hit, the index of the target in hitTarget[]. Used for the second level.
size_t CamFindPointersMulti(const uint32_t* words, size_t n, uint32_t blockAddr, const uint32_t* sortedTargets,
                            size_t nTargets, uint32_t maxOff, CamPointerHit* out, size_t* hitTarget,
                            size_t count, size_t cap);

// Groups the readable, writable, cacheable pages of [start, end) into ranges,
// asking query(addr) for each step (MmQueryAddressProtect on the console).
// 0 / no-access / guard / no-cache / write-combine (GPU) pages are skipped.
typedef uint32_t (*CamQueryProtect)(uint32_t addr, void* ctx);
bool   CamProtectIsData(uint32_t protect);
size_t CamBuildRanges(CamQueryProtect query, void* ctx, uint32_t start, uint32_t end, uint32_t step,
                      CamRange* out, size_t count, size_t cap);

// Applies one mouse movement to the camera angles, same scale as the Call of
// Duty direct aim (10.5 mouse counts per degree at sensitivity 10000).
// yaw / pitch are updated in place (pitch may be null).
void CamApplyMouse(float* yaw, float* pitch, int32_t dx, int32_t dy, int32_t sensitivity,
                   bool invertY, const LearnedCamera& e);

// ---------------------------------------------------------------------------
// Where to search: the writable sections of the game's executable
// ---------------------------------------------------------------------------

// Reads the PE section table that ntHeaders points to (either the "PE\0\0"
// header itself or the "MZ" header in front of it; big- or little-endian
// fields, detected from the PowerPC machine id). Writes the writable,
// non-executable sections as absolute ranges (imageBase + RVA).
// headerBytes = how many bytes are readable at ntHeaders.
// Returns the number of ranges written, 0 if the header is not understood.
size_t CamParseWritableSections(const uint8_t* ntHeaders, size_t headerBytes, uint32_t imageBase,
                                CamRange* out, size_t cap);
