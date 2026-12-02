#pragma once
#include <string>

// Live input JSON from the plugin's memory (live_input.h). pluginName: the plugin's
// file name as DashLaunch loaded it ("X360Remap.xex"). true = out holds the latest
// JSON. Looks the block up at most every 2 s until found, then only copies it.
// `found` is written once, the first time the block is found ("" before).
bool ReadLiveInputJson(const char* pluginName, std::string& out, std::string& found);
