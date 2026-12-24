#pragma once
#include "core/core.h"
#include "core/math.h"
namespace blk {
struct Entity;
// World-space positions of an entity's children (the spline control points),
// ordered by creation (entity id). Used by CPath splines.
std::vector<vec3> splineControlPoints(const Entity& root);
// Uniform Catmull-Rom spline through control points, with arc-length table.
struct Spline {
    std::vector<vec3> p;
    bool closed = false;
    float totalLen = 0;
    std::vector<vec3> samples;        // dense polyline for arc-length lookup
    std::vector<float> sampleDist;    // cumulative length at each sample
    void build();
    vec3 pointAt(float t) const;      // t: 0..1 across segments (parameter space)
    vec3 tangentAt(float t) const;
    vec3 pointAtDist(float d) const;  // arc-length parameterisation
    vec3 tangentAtDist(float d) const;
};
Spline splineOf(const Entity& root);
}
