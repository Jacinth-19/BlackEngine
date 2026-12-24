// Black Engine - video playback (see video.h). Format:
//
//   magic "BVID", u32 width, u32 height, u32 frameCount, u32 reserved
//   per frame: u32 byteLength, u32 delayMs
//   frame payloads back to back (PNG or JPEG; decoded with stb_image)
//
// Cooked with: blackcook video <folder-of-images | .gif | .png> out.bvid [fps]
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "runtime/video.h"
#include "runtime/world.h"
#include "core/core.h"
#include <cstring>
#include <algorithm>
namespace blk {
std::string videoPathFor(const std::string& source) {
    std::string s = source;
    if (s.rfind("video/", 0) == 0) s = s.substr(6);
    if (s.size() > 5 && s.substr(s.size() - 5) == ".bvid") s = s.substr(0, s.size() - 5);
    return "video/" + s + ".bvid";
}
bool VideoPlayer::open(const std::string& p) {
    close();
    path = p;
    if (!readFile(p, data) || data.size() < 20 || memcmp(data.data(), "BVID", 4)) { LOGW("[video] cannot open %s", p.c_str()); data.clear(); return false; }
    auto rd = [&](size_t o) { uint32_t v; memcpy(&v, data.data() + o, 4); return v; };
    w = rd(4); h = rd(8); uint32_t n = rd(12);
    if (!w || !h || !n || 20ull + (uint64_t)n * 8 > data.size()) { LOGW("[video] bad .bvid header: %s", p.c_str()); data.clear(); return false; }
    fr.clear(); total = 0;
    size_t payload = 20 + (size_t)n * 8, bytePos = payload;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t len = rd(20 + i * 8), delay = rd(24 + i * 8);
        if (!len || bytePos + len > data.size()) { LOGW("[video] corrupt frame %u in %s", i, p.c_str()); fr.clear(); data.clear(); return false; }
        fr.push_back({(uint32_t)bytePos, len, delay ? delay : 100});
        total += fr.back().delayMs / 1000.f;
        bytePos += len;
    }
    played = 0; t = 0; ended = false; isPlaying = false;
    showFrame(0); cur = 0;
    LOGI("[video] %s: %ux%u, %d frames, %.2f s", p.c_str(), w, h, (int)fr.size(), total);
    return true;
}
void VideoPlayer::close() {
    if (im.h) { gpu.destroy(im); im = Image{}; }
    data.clear(); fr.clear(); cur = -1; played = t = 0; isPlaying = false;
}
bool VideoPlayer::showFrame(int i) {
    if (i < 0 || i >= (int)fr.size()) return false;
    int fw = 0, fh = 0, comp = 0;
    uint8_t* px = stbi_load_from_memory(data.data() + fr[i].off, (int)fr[i].len, &fw, &fh, &comp, 4);
    if (!px) { LOGW("[video] frame %d decode failed in %s", i, path.c_str()); return false; }
    std::vector<uint8_t> buf;
    const uint8_t* src = px;
    if ((uint32_t)fw != w || (uint32_t)fh != h) { // forgiving nearest-neighbour resample to header size
        buf.resize((size_t)w * h * 4);
        for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++) {
            const uint8_t* s = px + ((size_t)(y * fh / h) * fw + (x * fw / w)) * 4;
            memcpy(&buf[(size_t)y * w * 4 + x * 4], s, 4);
        }
        src = buf.data();
    }
    if (!im.h) im = gpu.image(w, h, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1);
    std::vector<size_t> off{0};
    gpu.uploadImage(im, src, (size_t)w * h * 4, off);
    stbi_image_free(px);
    return true;
}
void VideoPlayer::play() { if (ready() && ended) seek(0); if (ready()) isPlaying = true; }
void VideoPlayer::pause() { isPlaying = false; }
void VideoPlayer::stop() { isPlaying = false; ended = false; played = 0; t = 0; if (ready() && showFrame(0)) cur = 0; }
void VideoPlayer::seek(float seconds) {
    if (!ready()) return;
    seconds = seconds < 0 ? 0 : (seconds > total ? total : seconds);
    float acc = 0; int idx = (int)fr.size() - 1;
    for (int i = 0; i < (int)fr.size(); i++) { float d = fr[i].delayMs / 1000.f; if (seconds < acc + d) { idx = i; break; } acc += d; }
    if (showFrame(idx)) cur = idx;
    t = seconds - acc; played = seconds; ended = false;
}
void VideoPlayer::update(float dt) {
    if (!ready() || !isPlaying || dt <= 0) return;
    float sdt = dt * speed; t += sdt; played += sdt;
    while (cur >= 0 && t >= fr[cur].delayMs / 1000.f) {
        t -= fr[cur].delayMs / 1000.f;
        int n = cur + 1;
        if (n >= (int)fr.size()) {
            if (loop) { n = 0; played = 0; }
            else { isPlaying = false; ended = true; t = 0; played = total; return; }
        }
        if (!showFrame(n)) { isPlaying = false; return; }
        cur = n;
    }
}
void VideoPlayer::stepFrames(int n) {
    if (!ready() || !n) return;
    int target = cur + n;
    if (loop) { int m = (int)fr.size(); target = ((target % m) + m) % m; }
    else target = std::clamp(target, 0, (int)fr.size() - 1);
    if (target == cur) return;
    if (!showFrame(target)) return;
    cur = target; t = 0;
    float acc = 0; for (int i = 0; i < cur; i++) acc += fr[i].delayMs / 1000.f;
    played = acc; ended = false;
}
void videoEnsure(CVideo& v) {
    std::string want = videoPathFor(v.source);
    if (!v.vp || v.vp->path != want) {
        v.vp = std::make_shared<VideoPlayer>();
        if (!v.vp->open(want)) { v.audioHandle = -1; v.wasPlaying = false; return; }
        if (v.startTime > 0) v.vp->seek(v.startTime);
        if (v.autoplay) v.vp->play();
    }
    v.vp->setLoop(v.loop); v.vp->setSpeed(v.speed);
    // Sidecar audio (a wav cooked next to the .bvid, or any resolvable sound):
    // starts with playback, stops on pause/end, restarts on loop wrap. The
    // audio backend has no per-sound seek, so pause/resume restarts from 0.
    bool pl = v.vp->playing();
    // An explicit Audio field wins; otherwise fall back to the sidecar the
    // cooker wrote next to the .bvid (<source>.bvid.wav, reached via "../"
    // because the audio resolver prefixes "audio/"). Videos cooked from
    // frame folders/GIFs have no sidecar and simply stay silent.
    std::string aud = v.audio;
    if (aud.empty() && !v.source.empty()) aud = "../" + videoPathFor(v.source);
    if (!aud.empty()) {
        bool wrapped = pl && v.wasPlaying && v.vp->time() < v.lastTime - .25f;
        if ((pl && !v.wasPlaying) || wrapped) {
            if (v.audioHandle >= 0) audioStop(v.audioHandle);
            v.audioHandle = audioPlay(aud, v.audioVolume, std::clamp(v.speed, .25f, 4.f), v.loop);
            if (v.audioHandle >= 0) LOGI("[video] %s audio started (%s)", v.source.c_str(), aud.c_str());
        }
        if (!pl && v.wasPlaying && v.audioHandle >= 0) { audioStop(v.audioHandle); v.audioHandle = -1; }
        if (pl && v.audioHandle >= 0) audioSetPitch(v.audioHandle, std::clamp(v.speed, .25f, 4.f));
    }
    v.wasPlaying = pl; v.lastTime = v.vp->time();
}
}
