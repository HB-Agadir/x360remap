#pragma once
// Devices of the plugin's X360Remap_status.json (CONTRACT.md): "kind" -> one letter,
// and the controller list of the device bar (2026-11-28: original Xbox 360
// controllers, kind "xbox", first, then USB controllers). Pure, tested on PC.
#include <stdint.h>
#include <string.h>

inline char StatusDeviceKind(const char* kind) {
    if (!strcmp(kind, "keyboard"))   return 'k';
    if (!strcmp(kind, "mouse"))      return 'm';
    if (!strcmp(kind, "controller")) return 'c';
    if (!strcmp(kind, "xbox"))       return 'x';
    return 0;
}

// kinds[i] = StatusDeviceKind of device i. Returns the number written to vid/pid.
inline int PadsXboxFirst(const char* kinds, const uint16_t* vids, const uint16_t* pids, int count,
                         uint16_t* vid, uint16_t* pid, int max) {
    int n = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < count && n < max; i++)
            if (kinds[i] == (pass == 0 ? 'x' : 'c')) { vid[n] = vids[i]; pid[n] = pids[i]; n++; }
    return n;
}
