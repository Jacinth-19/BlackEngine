#pragma once
#include "core/core.h"
#include <deque>
namespace blk {
// Visual-script debugger state, shared by the Lua vscript runtime and the
// editor's Visual Script Debugger window. Breakpoints are node ids; stepping
// runs exactly one node then pauses again (cooperative, frame-polled).
void vsdbgLog(const std::string& msg);
const std::deque<std::string>& vsdbgTrace();
void vsdbgClear();
void vsdbgSetBreak(const std::string& id, bool on);
bool vsdbgIsBreak(const std::string& id);
void vsdbgSetBreakMode(bool on);
bool vsdbgBreakMode();
void vsdbgStep();
// Called by the script runtime before executing a node. Returns 1 while the
// script should pause (yield), 0 to run the node.
int vsdbgDecide(const std::string& id);
// Editor/test helpers: reset all debugger state.
void vsdbgReset();
}
