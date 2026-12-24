// Black Engine - visual script debugger state machine (see vsdbg.h).
#include "runtime/vsdbg.h"
#include <set>
namespace blk {
namespace {
std::deque<std::string> trace;
std::set<std::string> breaks;
bool breakMode = false;
bool stepArmed = false;    // a Step was requested while paused at a breakpoint
bool pauseNext = false;    // after a stepped node, pause at the very next node
std::string pausedAt;      // node id we are currently paused at (sticky)
}
void vsdbgLog(const std::string& msg) {
    trace.push_back(msg);
    while (trace.size() > 400) trace.pop_front();
}
const std::deque<std::string>& vsdbgTrace() { return trace; }
void vsdbgClear() { trace.clear(); }
void vsdbgSetBreak(const std::string& id, bool on) { if (on) breaks.insert(id); else breaks.erase(id); }
bool vsdbgIsBreak(const std::string& id) { return breaks.count(id) != 0; }
void vsdbgSetBreakMode(bool on) { breakMode = on; if (!on) { stepArmed = false; pauseNext = false; pausedAt.clear(); } }
bool vsdbgBreakMode() { return breakMode; }
void vsdbgStep() { stepArmed = true; pauseNext = false; }
int vsdbgDecide(const std::string& id) {
    if (!breakMode) { pausedAt.clear(); return 0; }
    if (stepArmed) { stepArmed = false; pauseNext = true; pausedAt.clear(); return 0; }
    if (!pausedAt.empty()) return pausedAt == id ? 1 : 0;
    if (pauseNext) { pauseNext = false; pausedAt = id; return 1; }
    if (breaks.count(id)) { pausedAt = id; return 1; }
    return 0;
}
void vsdbgReset() { trace.clear(); breaks.clear(); breakMode = false; stepArmed = false; pauseNext = false; pausedAt.clear(); }
}
