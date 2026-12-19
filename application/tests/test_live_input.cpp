// g++ -std=c++11 -I.. test_live_input.cpp -o test_live_input && ./test_live_input
#include "live_input.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <vector>

static bool AllOk(const void*) { return true; }
static uintptr_t g_bad = 0;
static bool SkipBad(const void* p) { return (uintptr_t)p != g_bad; }

int main() {
    std::vector<unsigned char> img(64 * 1024 + 8, 0);
    unsigned char* base = &img[0];

    // Nothing there.
    assert(LiFind(base, (uint32_t)img.size(), AllOk) == 0);

    // A decoy with the magic words but no self pointer (the initial data).
    LiveInputBlock* decoy = (LiveInputBlock*)(base + 1024);
    decoy->magic1 = kLiveMagic1; decoy->magic2 = kLiveMagic2; decoy->self = 0;
    assert(LiFind(base, (uint32_t)img.size(), AllOk) == 0);

    // The real block, straddling a page boundary.
    LiveInputBlock* real = (LiveInputBlock*)(base + 0x3000 - 64);
    real->magic1 = kLiveMagic1; real->magic2 = kLiveMagic2; real->self = real;
    assert(LiFind(base, (uint32_t)img.size(), AllOk) == real);

    // The page holding the block cannot be read: not found, no crash.
    g_bad = ((uintptr_t)real) & ~(uintptr_t)0xFFF;
    assert(LiFind(base, (uint32_t)img.size(), SkipBad) == 0);

    // Nothing stable yet.
    char out[800];
    assert(LiCopy(real, out, sizeof(out)) == 0);

    const char* js = "{ \"keyCode\": 4, \"tick\": 7 }";
    real->len = (int32_t)strlen(js);
    memcpy(real->json, js, real->len);
    real->seq = 2;
    assert(LiCopy(real, out, sizeof(out)) == (int)strlen(js));
    assert(strcmp(out, js) == 0);

    // Being written: no copy.
    real->seq = 3;
    assert(LiCopy(real, out, sizeof(out)) == 0);
    real->seq = 4;

    // Too small a buffer, or a bad length: no copy, no overflow.
    assert(LiCopy(real, out, 8) == 0);
    real->len = 5000;
    assert(LiCopy(real, out, sizeof(out)) == 0);

    // Log ring: not wrapped, wrapped (cut first line dropped), missing.
    char ring[16];
    memcpy(ring, "a\nbb\n", 5);
    real->logTail = ring; real->logTailSize = sizeof(ring); real->logTailPos = 5;
    assert(LiCopyTail(real) == "a\nbb\n");
    memcpy(ring, "ne4\nline5\nXXline", 16);   // positions 0-15 after 26 bytes: start = 26 % 16 = 10
    real->logTailPos = 26;
    assert(LiCopyTail(real) == "line5\n");   // "XXline" + "ne4\nline5\n", cut line dropped
    real->logTail = 0;
    assert(LiCopyTail(real).empty());
    assert(LiCopyTail(0).empty());

    // Key queue (R4): none on an older plugin, new presses only, the oldest dropped past 32.
    uint16_t keys[40];
    uint32_t last = 0;
    assert(LiTakeKeys(real, last, keys, 40) == -1);
    real->keyMagic = kKeyMagic;
    assert(LiTakeKeys(real, last, keys, 40) == 0);
    real->keyRing[0] = 0x0204; real->keyRing[1] = 0x0005; real->keyCount = 2;
    assert(LiTakeKeys(real, last, keys, 40) == 2 && keys[0] == 0x0204 && keys[1] == 0x0005 && last == 2);
    assert(LiTakeKeys(real, last, keys, 40) == 0);
    real->keyCount = 50;   // 48 more came in: only the last 32 are still there
    assert(LiTakeKeys(real, last, keys, 40) == 32 && last == 50);
    real->keyCount = 53;
    assert(LiTakeKeys(real, last, keys, 2) == 2 && last == 52 && LiTakeKeys(real, last, keys, 2) == 1);

    printf("test_live_input: all passed\n");
    return 0;
}
