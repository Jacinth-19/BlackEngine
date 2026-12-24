// Black Engine - KTX2 container parsing (see ktx2.h).
#include "ktx2.h"
#include <cstring>
namespace blk {
static const uint8_t KTX2_ID[12] = {0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, 0x0D, 0x0A, 0x1A, 0x0A};
bool ktx2IsKtx2(const uint8_t* d, size_t n) { return n >= 12 && !memcmp(d, KTX2_ID, 12); }
static uint32_t rd32(const uint8_t*& p) { uint32_t v; memcpy(&v, p, 4); p += 4; return v; }
static uint64_t rd64(const uint8_t*& p) { uint64_t v; memcpy(&v, p, 8); p += 8; return v; }
// Header: identifier[12], then 9 x u32 (vkFormat, typeSize, w, h, depth, layers, faces,
// levels, scheme), dfdOff/dfdLen/kvdOff/kvdLen (u32), sgdOff (u64), then the level index.
bool ktx2Parse(const uint8_t* d, size_t n, Ktx2Info& out) {
    if (!ktx2IsKtx2(d, n) || n < 80) return false;
    const uint8_t* p = d + 12;
    out.vkFormat = rd32(p); rd32(p); // typeSize
    out.w = rd32(p); out.h = rd32(p);
    uint32_t depth = rd32(p), layers = rd32(p), faces = rd32(p), levels = rd32(p), scheme = rd32(p);
    uint32_t dfdOff = rd32(p), dfdLen = rd32(p); rd32(p); rd32(p); rd64(p); // kvd, sgd
    if (!out.w || !out.h || depth != 0 || faces != 1 || layers > 1 || scheme != 0) return false;
    if (levels < 1 || levels > 16) return false;
    if ((uint64_t)dfdOff + dfdLen > n || dfdLen < 44) return false;
    if (80ull + (uint64_t)levels * 24 > n) return false;
    out.mips = levels; out.levels.clear();
    const uint8_t* q = d + 80;
    for (uint32_t i = 0; i < levels; i++) {
        Ktx2Level lv; lv.off = rd64(q); lv.len = rd64(q); rd64(q); // uncompressed length (== len, scheme 0)
        if (!lv.len || lv.off + lv.len > n) return false;
        out.levels.push_back(lv);
    }
    return true;
}
bool ktx2BlockInfo(uint32_t f, Ktx2Kind& kind, uint32_t& bw, uint32_t& bh, uint32_t& bytes, bool& srgb) {
    kind = KTX2_UNKNOWN; bw = bh = bytes = 0; srgb = false;
    // ASTC 2D LDR: UNORM/SRGB pairs starting at 157 (4x4), footprint order below.
    if (f >= 157 && f <= 184) {
        static const uint8_t dims[14][2] = {{4,4},{5,4},{5,5},{6,5},{6,6},{8,5},{8,6},{8,8},{10,5},{10,6},{10,8},{10,10},{12,10},{12,12}};
        uint32_t i = (f - 157) / 2; srgb = (f - 157) & 1; kind = KTX2_ASTC;
        bw = dims[i][0]; bh = dims[i][1]; bytes = 16; return true;
    }
    // ASTC 2D SFLOAT (VK_FORMAT_ASTC_*_SFLOAT_BLOCK, extension values 1000168000+).
    if (f >= 1000168000u && f <= 1000168026u) {
        static const uint8_t dims[14][2] = {{4,4},{5,4},{5,5},{6,5},{6,6},{8,5},{8,6},{8,8},{10,5},{10,6},{10,8},{10,10},{12,10},{12,12}};
        uint32_t i = (f - 1000168000u) / 2; kind = KTX2_ASTC;
        bw = dims[i][0]; bh = dims[i][1]; bytes = 16; return true;
    }
    if (f == 43 || f == 44) { kind = KTX2_RGBA8; bw = bh = 1; bytes = 4; srgb = f == 43; return true; } // R8G8B8A8 SRGB/UNORM
    // BC1 RGB 131/132, BC1 RGBA 133/134, BC2 135/136, BC3 137/138, BC4 139/140, BC5 141/142 (8-byte for BC1/BC4/BC5).
    if ((f >= 131 && f <= 142) || f == 145 || f == 146) {
        static const bool srgbT[12] = {false,true,false,true,false,true,false,true,false,true,false,true};
        kind = KTX2_BC; bw = bh = 4;
        srgb = f <= 142 ? srgbT[f - 131] : f == 146;
        bytes = (f <= 134 || (f >= 139 && f <= 142)) ? 8 : 16;
        return true;
    }
    return false;
}
}
