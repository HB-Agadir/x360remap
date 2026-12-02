#pragma once
// The user's X360Remap profile for the X360Remap pad next to Xenia (studio bridge step 2,
// 2026-11-23). The plugin's own mapping engine resolves the chosen keyboard and mouse (device
// keys over the default layout, then each game profile); the result is written as
// x360remap_pad_profile.txt next to Xenia's xinput1_4.dll, in the format the pad reads
// (xenia-camera-finder/xinput_pad/pad_logic.h): one profile for the console and for Xenia.
#include <stdint.h>
#include <string>

struct HidDeviceMapping;

// Inverse of HidUsageFromScan: the PC scan code of a HID key (physical position).
bool ScanFromHidUsage(uint8_t usage, uint16_t* scan, bool* ext);

// keyboard / mouse may be null (none chosen): the default layout / default buttons.
std::string BuildPadProfile(const HidDeviceMapping* keyboard, const HidDeviceMapping* mouse);

// Written next to the pad (temporary file, then replace). false + err on failure.
bool WritePadProfile(const std::string& xeniaDir, const std::string& text, std::string& err);
