// Cooked asset formats shared by the cooker and the runtime.
#pragma once
#include <cstdint>
#include "core/math.h"
namespace blk {
enum Shading : uint32_t { SH_STANDARD = 0, SH_SKIN = 1, SH_HAIR = 2, SH_EYE = 3, SH_GLASS = 4, SH_UNLIT = 5, SH_FABRIC = 6, SH_MIRROR = 7 };
enum MatFlags : uint32_t { MF_BLEND = 1, MF_CUTOUT = 2, MF_DOUBLE = 4, MF_GRAPH = 8, MF_STOCHASTIC = 16, MF_HEXSTOCH = 32 }; // Batch FI: hex stochastic tiling
struct Vertex {              // 48 bytes
    float p[3]; int8_t n[4]; int8_t t[4]; float uv[2];
    uint8_t c[4];            // sqrt(linear rgb), alpha
    uint8_t mr[4];           // roughness, metallic, ao, unused
    uint8_t j[4]; uint8_t w[4];
    int8_t blink[4];         // delta * 127 / 0.02 m
};
struct BmdlHeader { char magic[4]; uint32_t version, nVerts, nIdx, nSub, nMat, nJoint, nClip; float bmin[3], bmax[3]; };
struct BmdlSub { uint32_t mat; uint32_t first[3], count[3]; };
struct BmdlMat { char name[48]; char albedo[64], normal[64], orm[64]; uint32_t shading, flags; float base[4]; float mr[2]; float pad[2]; };
struct BmdlJoint { char name[40]; int32_t parent; float t[3]; float q[4]; float ibm[16]; };
struct BmdlClip { char name[32]; float duration; uint32_t frames; };   // followed by frames*(vec3 root + nJoint*4 int16 quat)
struct BtexHeader { char magic[4]; uint32_t w, h, mips, srgb, block; }; // ASTC block x block, mips tightly packed
constexpr float BLINK_SCALE = 0.02f;
}
