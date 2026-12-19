#pragma once
#include <string>

// Live input JSON from the plugin's memory (live_input.h). pluginName: the plugin's
// file name as DashLaunch loaded it ("X360Remap.xex"). true = out holds the latest
// JSON. Looks the block up at most every 2 s until found, then only copies it.
// `found` is written once, the first time the block is found ("" before).
bool ReadLiveInputJson(const char* pluginName, std::string& out, std::string& found);
// The block's info part: the plugin's working folder base as an object path ("" = not known
// yet), its drive name, and its last log lines. false = block not found (plugin not running).
bool ReadPluginInfo(const char* pluginName, std::string& folder, std::string& drive, std::string& logTail);
// USB ports the plugin last read, bit c * 8 + p: a device sits there / a HID add claimed it.
// false = plugin not running or ports not read yet.
bool ReadPluginPorts(const char* pluginName, unsigned int& present, unsigned int& owned);
// Key presses queued by the plugin since `last` (code | HID modifiers << 8), last moved past
// them. -1 = plugin not running or too old to have the queue.
int ReadPluginKeys(const char* pluginName, unsigned int& last, unsigned short* out, int cap);
