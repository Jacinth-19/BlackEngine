#pragma once
// Profiling zones: always-on self timers (they feed the editor Statistics
// panel) that also emit matching Tracy zones when the Tracy client library
// is built in (BLACK_TRACY=ON, the default). Connect the Tracy server app
// (profiler capture) to get the full timeline; with no server attached the
// client cost is negligible and the self-timers still work standalone.
#include <chrono>
#include <cstdint>
#include <map>
#include <string>

#ifdef TRACY_ENABLE
#include "tracy/Tracy.hpp"
#endif

namespace blk {

struct ZoneStat {
    float last = 0, avg = 0, mx = 0;
    int n = 0;
    void add(float ms) { last = ms; avg += (ms - avg) / float(++n); if (ms > mx) mx = ms; }
};
inline std::map<std::string, ZoneStat>& zoneStats() { static std::map<std::string, ZoneStat> m; return m; }
inline void zoneRecord(const char* n, float ms) { zoneStats()[n].add(ms); }

struct BkZone {
    const char* name;
    std::chrono::steady_clock::time_point t0;
#ifdef TRACY_ENABLE
    tracy::SourceLocationData loc;
    tracy::ScopedZone zone;
    BkZone(const char* n) : name(n), t0(std::chrono::steady_clock::now()), loc{n, __FUNCTION__, __FILE__, (uint32_t)__LINE__, 0}, zone{&loc, true} {}
#else
    BkZone(const char* n) : name(n), t0(std::chrono::steady_clock::now()) {}
#endif
    ~BkZone() { zoneRecord(name, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count()); }
};

#ifdef TRACY_ENABLE
#define BK_FRAME() FrameMark
#else
#define BK_FRAME() ((void)0)
#endif

} // namespace blk

#define BK_ZONE(name) blk::BkZone _bkzone_##__LINE__(name)
