#pragma once
// The X360Remap pad for Xenia (xenia-camera-finder/xinput_pad) is embedded in the
// Studio exe (RCDATA X360REMAP_PAD) and written as xinput1_4.dll next to Xenia, which
// loads it from its own folder (proven 2026-11-22 for Canary and Mousehook).
#include <windows.h>
#include <string>

enum PadState { PAD_NONE, PAD_CURRENT, PAD_OLD, PAD_FOREIGN };

// existing = bytes of the xinput1_4.dll next to Xenia ("" if none): ours (same bytes),
// an older X360Remap pad (has "X360Remap pad"), or another tool's DLL.
PadState PadClassify(const std::string& existing, const std::string& ours);
// The page asks before writing (the first time, or over another tool's DLL); our own
// older pad is updated without asking.
bool PadNeedsConsent(PadState s);

// Writes ours as xeniaDir\xinput1_4.dll (temporary file, then replace). A foreign DLL
// is moved to xinput1_4.dll.before_x360remap (.2, .3... when that one exists: a backup
// is never overwritten). false + err when the folder is missing or the file is in use.
bool PadInstallBytes(const std::string& xeniaDir, const std::string& ours, std::string& err);

bool ResourceBytes(const wchar_t* name, std::string& out);   // an RCDATA file embedded in the exe
bool PadOurBytes(std::string& out);                        // the DLL inside this exe
PadState PadStateIn(const std::string& xeniaDir);
bool PadInstall(const std::string& xeniaDir, std::string& err);

// The xinput1_4.dll of that folder is among the modules of process pid (Xenia started
// with the pad). false when the process cannot be read.
bool PadLoadedIn(DWORD pid, const std::string& xeniaDir);
