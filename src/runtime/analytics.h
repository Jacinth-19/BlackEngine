#pragma once
#include "core/core.h"
#include "runtime/world.h"  // for the json alias
namespace blk {
// Local-first analytics: events queue in memory and flush as JSON lines to
// <writeDir>/analytics.jsonl. No network I/O, no third-party endpoints;
// disable entirely with analyticsSetEnabled(false) (queued events are dropped).
void analyticsTrack(const std::string& ev, const json& data);
void analyticsSetEnabled(bool on);
bool analyticsEnabled();
int analyticsFlush();       // returns number of events written
int analyticsPending();
void analyticsUpdate(float dt);  // flushes every 30 s when events are queued
void analyticsResetSession();
}
