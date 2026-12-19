#pragma once
// Live input block of the plugin, read from memory (2026-11-30).
// Tester Kasara: the plugin's working folder was its own X360R: link, where it
// does not write input_state.json (it froze the console), so the Studio had no
// mouse / keyboard. The plugin also keeps that JSON in a LiveInputBlock inside
// its image (X360Remap/main.cpp, PublishLiveInput). Same layout on both sides:
// change both together.
// Header only, no console API: tested with g++ (tests/test_live_input.cpp).
#include <stdint.h>
#include <string.h>
#include <string>

struct LiveInputBlock {
    uint32_t magic1, magic2;      // 'X36R' 'LIVE'
    LiveInputBlock* self;         // its own address, set by the plugin at run time
    volatile int32_t seq;         // odd while being written
    volatile int32_t len;
    char json[768];
    // Info part (2026-12-03, HB: a report came with an empty log because the Studio read the
    // log in its own folder, not the plugin's). Set by the plugin from boot on.
    char folder[96];              // working folder as an object path ("\Device\Mass0\" + X360RemapStudio), "" = unknown
    char drive[16];               // the same as the plugin names it ("X360UI:")
    const char* logTail;          // ring of the last log lines, in the plugin's memory
    uint32_t logTailSize;
    volatile uint32_t logTailPos; // bytes ever written into the ring
    // USB ports (2026-12-03, port assistant): bit c * 8 + p. present = a device sits there,
    // owned = a HID add (keyboard, mouse, dongle) claimed it. portsRead 0 = not read yet.
    volatile uint32_t portsRead, portPresent, portOwned;
    // Key queue (R4, 2026-12-07): every new key press, code | HID modifiers << 8.
    uint32_t keyMagic;            // kKeyMagic, else an older plugin (its block ends above)
    volatile int32_t keyCount;    // presses ever queued; entry i is keyRing[i & 31]
    uint16_t keyRing[32];
};

static const uint32_t kLiveMagic1 = 0x58333652, kLiveMagic2 = 0x4C495645, kKeyMagic = 0x4B455951;

// The presses queued since `last` (at most cap, the oldest dropped when more than 32 came in
// between), last moved past them. -1 = this plugin has no key queue.
inline int LiTakeKeys(const LiveInputBlock* b, uint32_t& last, uint16_t* out, int cap) {
    if (!b || b->keyMagic != kKeyMagic) return -1;
    const uint32_t count = (uint32_t)b->keyCount;
#ifdef _XBOX
    __lwsync();
#endif
    if (count - last > 32) last = count - 32;
    int n = 0;
    while (last != count && n < cap) out[n++] = b->keyRing[last++ & 31];
    return n;
}

// Finds the block in [base, base + size). pageOk(p) says whether the 4 KB page
// holding p can be read. The self check means a copy of the magic words
// elsewhere (or the plugin's initial data) never matches.
template <class PageOk>
const LiveInputBlock* LiFind(const unsigned char* base, uint32_t size, PageOk pageOk) {
    if (!base || size < sizeof(LiveInputBlock)) return 0;
    const uint32_t step = sizeof(uint32_t);
    const uintptr_t start = ((uintptr_t)base + step - 1) & ~(uintptr_t)(step - 1);
    const uintptr_t end = (uintptr_t)base + size - sizeof(LiveInputBlock);
    uintptr_t okPage = 1, badPage = 1;   // last page checked (1 = none)
    for (uintptr_t p = start; p <= end; p += step) {
        const uintptr_t page = p & ~(uintptr_t)0xFFF;
        if (page == badPage) { p = page + 0x1000 - step; continue; }
        if (page != okPage) {
            if (!pageOk((const void*)page)) { badPage = page; p = page + 0x1000 - step; continue; }
            okPage = page;
        }
        const uint32_t* w = (const uint32_t*)p;
        if (w[0] != kLiveMagic1) continue;
        // The block may straddle a page: check its last byte's page too.
        const uintptr_t last = (p + sizeof(LiveInputBlock) - 1) & ~(uintptr_t)0xFFF;
        if (last != page && !pageOk((const void*)last)) continue;
        const LiveInputBlock* b = (const LiveInputBlock*)p;
        if (b->magic2 == kLiveMagic2 && b->self == b) return b;
    }
    return 0;
}

// Copies the JSON under the sequence lock. Returns its length (0 = nothing
// stable yet); out is 0-terminated.
inline int LiCopy(const LiveInputBlock* b, char* out, int cap) {
    if (!b || !out || cap <= 1) return 0;
    for (int tries = 0; tries < 16; tries++) {
        const int32_t s1 = b->seq;
        if (s1 & 1) continue;
#ifdef _XBOX
        __lwsync();
#endif
        const int32_t n = b->len;
        if (n <= 0 || n >= cap || n > (int32_t)sizeof(b->json)) return 0;
        memcpy(out, b->json, n);
#ifdef _XBOX
        __lwsync();
#endif
        if (b->seq == s1) { out[n] = '\0'; return n; }
    }
    return 0;
}

// The log ring, oldest byte first (the first, maybe cut, line dropped once it wrapped).
// No lock: a line being written while this copies may come out garbled.
inline std::string LiCopyTail(const LiveInputBlock* b) {
    std::string out;
    if (!b || !b->logTail || b->logTailSize == 0 || b->logTailSize > (1u << 20)) return out;
    const uint32_t pos = b->logTailPos, size = b->logTailSize;
    if (pos <= size) return std::string(b->logTail, pos);
    const uint32_t start = pos % size;
    out.assign(b->logTail + start, size - start);
    out.append(b->logTail, start);
    const size_t nl = out.find('\n');
    return nl == std::string::npos ? std::string() : out.substr(nl + 1);
}
