// Black Engine - crash reporting.
//
// Installs signal/exception handlers that write a plain-text report (reason,
// fault address, registers where available, backtrace, and any context set
// with crashSetContext) to <save dir>/crashes/crash-<time>.txt, keeping the
// most recent 20. Reports are local files only - nothing is uploaded.
#pragma once
#include <string>
namespace blk {
void crashInit(const std::string& appName);
void crashSetContext(const std::string& key, const std::string& value);
bool crashWriteReport(const char* reason);   // manual trigger (also used by the signal path)
std::string crashDir();
}
