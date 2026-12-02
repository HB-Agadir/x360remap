#pragma once
#include <string>

// Sends a problem report to tools/report_receiver (plain HTTP). true = the receiver
// stored it; false = `why` says what failed ("no network (DNS)", "connect", "HTTP 429"...).
bool SendProblemReport(const std::string& report, std::string& why);
