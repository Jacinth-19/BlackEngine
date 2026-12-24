// Black Engine - KTX2 container support (Khronos KTX 2.0).
// Reads GPU-compressed textures (ASTC / BCn) and plain RGBA8 from .ktx2 files.
// Basis Universal payloads (vkFormat == 0) are recognised but not transcoded.
#pragma once
#include <cstdint>
#include <vector>
#include <cstddef>
namespace blk {
struct Ktx2Level { uint64_t off = 0, len = 0; };
struct Ktx2Info {
    uint32_t w = 0, h = 0, mips = 0, vkFormat = 0;
    std::vector<Ktx2Level> levels; // index entry i = mip i (entry 0 is the base level)
};
bool ktx2IsKtx2(const uint8_t* d, size_t n);
bool ktx2Parse(const uint8_t* d, size_t n, Ktx2Info& out);
enum Ktx2Kind { KTX2_UNKNOWN, KTX2_ASTC, KTX2_BC, KTX2_RGBA8 };
// Block footprint for a Vulkan format number; srgb set for the *_SRGB_BLOCK variants.
bool ktx2BlockInfo(uint32_t vkFormat, Ktx2Kind& kind, uint32_t& bw, uint32_t& bh, uint32_t& bytes, bool& srgb);
}
