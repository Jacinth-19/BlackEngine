// Black Engine - local analytics queue flushed to JSONL (see analytics.h).
#include "runtime/analytics.h"
#include <deque>
#include <random>
namespace blk {
namespace {
std::deque<std::pair<std::string, json>> queue;
bool enabled = true;
std::string session;
std::string sessionId() {
    if (session.empty()) {
        static std::mt19937 rng((unsigned)(now() * 1000) ^ (unsigned)std::random_device{}());
        char buf[32];
        snprintf(buf, sizeof buf, "%08x", (unsigned)rng());
        session = buf;
    }
    return session;
}
}
void analyticsResetSession() { session.clear(); sessionId(); }
void analyticsTrack(const std::string& ev, const json& data) {
    if (!enabled) return;
    if (queue.size() > 1000) queue.pop_front();
    queue.push_back({ev, data});
}
void analyticsSetEnabled(bool on) { enabled = on; if (!on) queue.clear(); }
bool analyticsEnabled() { return enabled; }
int analyticsPending() { return (int)queue.size(); }
int analyticsFlush() {
    if (queue.empty() || vfs().writeDir.empty()) return 0;
    FILE* f = fopen((vfs().writeDir + "/analytics.jsonl").c_str(), "ab");
    if (!f) return 0;
    int n = 0;
    while (!queue.empty()) {
        auto& [ev, data] = queue.front();
        json line; line["ts"] = now(); line["session"] = sessionId(); line["ev"] = ev; line["data"] = data;
        std::string s = line.dump() + "\n";
        fwrite(s.data(), 1, s.size(), f);
        queue.pop_front(); n++;
    }
    fclose(f);
    return n;
}
void analyticsUpdate(float dt) {
    static float acc = 0;
    acc += dt;
    if (acc > 30.f) { acc = 0; analyticsFlush(); }
}
}
