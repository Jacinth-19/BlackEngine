// Black Engine - video playback from cooked .bvid files.
//
// A .bvid is a portable image-sequence container (PNG/JPEG frames + per-frame
// delays) produced by `blackcook video`. It decodes anywhere stb_image runs -
// desktop, mobile, llvmpipe - without a codec library. The VideoPlayer owns a
// single RGBA8 GPU image that frames are uploaded into as playback advances.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "runtime/gpu.h"
namespace blk {
struct CVideo;
struct VideoPlayer {
    bool open(const std::string& path);
    void close();
    bool ready() const { return !fr.empty(); }
    void play();
    void pause();
    void stop();
    void seek(float seconds);
    void setLoop(bool l) { loop = l; }
    void setSpeed(float s) { speed = s < .05f ? .05f : (s > 8 ? 8 : s); }
    float getSpeed() const { return speed; }
    void stepFrames(int n);
    void update(float dt);
    VkImageView view() const { return im.view; }
    uint32_t width() const { return w; }
    uint32_t height() const { return h; }
    int frame() const { return cur; }
    int frames() const { return (int)fr.size(); }
    float time() const { return played; }
    float duration() const { return total; }
    bool playing() const { return isPlaying; }
    std::string path;
private:
    struct Fr { uint32_t off = 0, len = 0, delayMs = 100; };
    std::vector<uint8_t> data;
    std::vector<Fr> fr;
    Image im;
    uint32_t w = 0, h = 0;
    int cur = -1;
    float t = 0, played = 0, total = 0;
    bool isPlaying = false, loop = true, ended = false;
    float speed = 1;
    bool showFrame(int i);
};
// Opens (or reopens, if the component's Source changed) the player's file.
void videoEnsure(CVideo& v);
// Resolves a component Source value ("intro", "video/intro", "video/intro.bvid") to a VFS path.
std::string videoPathFor(const std::string& source);
}
