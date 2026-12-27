// Black Engine - audio middleware on miniaudio (FMOD/Wwise-style feature set).
//
// Signal flow: voices -> per-bus gain -> per-bus peaking EQ -> per-bus reverb
// -> master limiter -> engine endpoint. Four buses: 0 SFX, 1 UI, 2 Ambience,
// 3 Music. On top of the graph sit named sound events with variations, RTPC
// parameters bound to bus gains/EQ/reverb, snapshots with timed blends,
// sidechain ducking, per-voice fades/pan/pitch, and a two-deck music crossfade.
//
// Set BLACK_AUDIO_NULL=1 to run on miniaudio's null backend (headless tests).
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_MP3
#define MA_NO_FLAC
#include "miniaudio.h"
#include <mutex>
#include "core/core.h"
#include "runtime/world.h"
#include <map>
#include <memory>
#include <cstdlib>
#include <cstring>
namespace blk {
// ------------------------------------------------------------------ fx nodes
struct GainNode { ma_node_base base; float gain = 1; };
static void gainProcess(ma_node* pNode, const float** ppIn, ma_uint32* nIn, float** ppOut, ma_uint32* nOut) {
    auto* self = (GainNode*)pNode; float g = self->gain;
    for (ma_uint32 i = 0; i < *nOut; i++) { ppOut[0][i * 2] = ppIn[0][i * 2] * g; ppOut[0][i * 2 + 1] = ppIn[0][i * 2 + 1] * g; }
    *nIn = *nOut;
}
static ma_node_vtable gainVtable = {gainProcess, nullptr, 1, 1, 0};
struct BiquadNode { // RBJ peaking EQ
    ma_node_base base;
    float x1[2] = {}, x2[2] = {}, y1[2] = {}, y2[2] = {};
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float gainDb = 0, freq = 1000, q = 1;
    bool dirty = true;
    void recompute(float sr) {
        float A = powf(10.f, gainDb / 40.f), w0 = 6.2831853f * freq / sr, alpha = sinf(w0) / (2 * q), cw = cosf(w0);
        float a0 = 1 + alpha / A;
        b0 = (1 + alpha * A) / a0; b1 = (-2 * cw) / a0; b2 = (1 - alpha * A) / a0; a1 = (-2 * cw) / a0; a2 = (1 - alpha / A) / a0;
        dirty = false;
    }
    void process(const float* in, float* out, ma_uint32 n, float sr) {
        if (dirty) recompute(sr);
        for (ma_uint32 i = 0; i < n; i++) for (int c = 0; c < 2; c++) {
            float x = in[i * 2 + c];
            float y = b0 * x + b1 * x1[c] + b2 * x2[c] - a1 * y1[c] - a2 * y2[c];
            x2[c] = x1[c]; x1[c] = x; y2[c] = y1[c]; y1[c] = y;
            out[i * 2 + c] = y;
        }
    }
};
static float gSR = 48000;
static void biquadProcess(ma_node* pNode, const float** ppIn, ma_uint32* nIn, float** ppOut, ma_uint32* nOut) {
    ((BiquadNode*)pNode)->process(ppIn[0], ppOut[0], *nOut, gSR); *nIn = *nOut;
}
static ma_node_vtable biquadVtable = {biquadProcess, nullptr, 1, 1, 0};
struct VerbNode { // Freeverb-style comb/allpass network, stereo, wet send level
    ma_node_base base;
    float wet = 0, room = .82f, damp = .45f;
    static constexpr int NC = 4, NA = 2, MAXC = 2048, MAXA = 1024;
    float combBuf[2][NC][MAXC] = {}, combFilt[2][NC] = {};
    int combPos[2][NC] = {}, combLen[NC] = {1116, 1277, 1422, 1557};
    float apBuf[2][NA][MAXA] = {};
    int apPos[2][NA] = {}, apLen[NA] = {556, 441};
    bool tuned = false;
    void tune(float sr) {
        float s = sr / 44100.f;
        for (int i = 0; i < NC; i++) combLen[i] = std::min(MAXC - 1, std::max(64, (int)lroundf(combLen[i] * s)));
        for (int i = 0; i < NA; i++) apLen[i] = std::min(MAXA - 1, std::max(32, (int)lroundf(apLen[i] * s)));
        tuned = true;
    }
    void process(const float* in, float* out, ma_uint32 n, float sr) {
        if (!tuned) tune(sr);
        float fb = .7f + room * .28f, dampK = damp, wetG = wet * .34f;
        for (ma_uint32 i = 0; i < n; i++) for (int c = 0; c < 2; c++) {
            float x = in[i * 2 + c], sum = 0;
            for (int k = 0; k < NC; k++) {
                int p = combPos[c][k];
                float o = combBuf[c][k][p];
                combFilt[c][k] = o * (1 - dampK) + combFilt[c][k] * dampK;
                combBuf[c][k][p] = x + combFilt[c][k] * fb;
                combPos[c][k] = p + 1 >= combLen[k] ? 0 : p + 1;
                sum += o;
            }
            float v = sum;
            for (int k = 0; k < NA; k++) {
                int p = apPos[c][k];
                float buf = apBuf[c][k][p];
                float o = -v + buf;
                apBuf[c][k][p] = v + buf * .5f;
                apPos[c][k] = p + 1 >= apLen[k] ? 0 : p + 1;
                v = o;
            }
            out[i * 2 + c] = x + v * wetG;
        }
    }
};
static void verbProcess(ma_node* pNode, const float** ppIn, ma_uint32* nIn, float** ppOut, ma_uint32* nOut) {
    ((VerbNode*)pNode)->process(ppIn[0], ppOut[0], *nOut, gSR); *nIn = *nOut;
}
static ma_node_vtable verbVtable = {verbProcess, nullptr, 1, 1, MA_NODE_FLAG_CONTINUOUS_PROCESSING};
struct LimiterNode {
    ma_node_base base;
    float gainSm = 1, thresh = .89f;
};
static void limiterProcess(ma_node* pNode, const float** ppIn, ma_uint32* nIn, float** ppOut, ma_uint32* nOut) {
    auto* self = (LimiterNode*)pNode; float g = self->gainSm;
    for (ma_uint32 i = 0; i < *nOut; i++) {
        float l = ppIn[0][i * 2], r = ppIn[0][i * 2 + 1];
        float peak = std::max(fabsf(l), fabsf(r));
        float target = peak > self->thresh ? self->thresh / peak : 1.f;
        g += (target - g) * (target < g ? .4f : .002f);
        ppOut[0][i * 2] = l * g; ppOut[0][i * 2 + 1] = r * g;
    }
    self->gainSm = g; *nIn = *nOut;
}
static ma_node_vtable limiterVtable = {limiterProcess, nullptr, 1, 1, MA_NODE_FLAG_CONTINUOUS_PROCESSING};
// ------------------------------------------------------------------ state
static ma_engine eng; static bool ok = false; float audioMaster = .8f;
static std::map<std::string, std::vector<uint8_t>> data;
constexpr int NV = 48, NB = 4;
struct Voice {
    ma_sound s; bool used = false, loop = false, spatial = false, music = false;
    float vol = 1, pan = 0;
    int bus = 0;
    blk::vec3 pos{};
    float fCur = 1, fTo = 1, fRate = 0; bool fStop = false;
};
static std::unique_ptr<Voice[]> voices;
struct Bus {
    GainNode gainN; BiquadNode eqN; VerbNode verbN;
    float level = 1, levelCur = 1, paramMul = 1, duck = 1;
    float verb = 0, verbCur = 0, verbParam = 0;
    float eqDb = 0, eqDbCur = 0, eqDbParam = 0, eqFreq = 1000;
};
static Bus buses[NB];
static const char* BUS_NAMES[NB] = {"SFX", "UI", "Ambience", "Music"};
struct TapNode { ma_node_base base; };
static std::vector<float> gCapBuf; static std::mutex gCapMx; static bool gCapOn = false;
static void tapProcess(ma_node* pNode, const float** ppIn, ma_uint32* nIn, float** ppOut, ma_uint32* nOut) {
    ma_uint32 n = std::min(*nIn, *nOut);
    if (ppIn[0] && ppOut[0] && n) memcpy(ppOut[0], ppIn[0], (size_t)n * 2 * sizeof(float));
    if (gCapOn && ppIn[0] && n) { std::lock_guard<std::mutex> l(gCapMx); const size_t cap = (size_t)90 * 48000 * 2; if (gCapBuf.size() + (size_t)n * 2 <= cap) { const float* in = ppIn[0]; gCapBuf.insert(gCapBuf.end(), in, in + (size_t)n * 2); } }
    *nIn = *nOut;
}
static ma_node_vtable tapVtable = {tapProcess, nullptr, 1, 1, 0};
static TapNode tapN;
static LimiterNode limiterN;
static bool busReady = false;
const char* audioBusName(int bus) { return (bus >= 0 && bus < NB) ? BUS_NAMES[bus] : "?"; }
static bool initFxNode(ma_node_vtable* vt, ma_node_base* base) {
    static ma_uint32 chIn[1] = {2}, chOut[1] = {2};
    ma_node_config cfg = ma_node_config_init();
    cfg.vtable = vt; cfg.pInputChannels = chIn; cfg.pOutputChannels = chOut;
    return ma_node_init(ma_engine_get_node_graph(&eng), &cfg, nullptr, base) == MA_SUCCESS;
}
static void attach(ma_node_base* from, ma_node_base* to) { ma_node_attach_output_bus((ma_node*)from, 0, (ma_node*)to, 0); }
void audioInit() {
    ma_engine_config c = ma_engine_config_init();
    c.channels = 2;
    static ma_context nullCtx; bool useNull = getenv("BLACK_AUDIO_NULL") != nullptr;
    if (useNull) { ma_backend backends[1] = {ma_backend_null}; if (ma_context_init(backends, 1, nullptr, &nullCtx) == MA_SUCCESS) c.pContext = &nullCtx; }
    if (ma_engine_init(&c, &eng) != MA_SUCCESS) { LOGW("audio: no output device, running silent"); return; }
    ok = true;
    gSR = ma_engine_get_sample_rate(&eng); if (!gSR) gSR = 48000;
    voices = std::make_unique<Voice[]>(NV);
    ma_engine_set_volume(&eng, audioMaster);
    // bus graph: gain -> eq -> verb -> limiter -> endpoint
    busReady = initFxNode(&limiterVtable, &limiterN.base) && initFxNode(&tapVtable, &tapN.base);
    if (busReady) { attach(&limiterN.base, &tapN.base); attach(&tapN.base, (ma_node_base*)ma_engine_get_endpoint(&eng)); }
    for (int b = 0; b < NB && busReady; b++) {
        busReady = initFxNode(&gainVtable, &buses[b].gainN.base) && initFxNode(&biquadVtable, &buses[b].eqN.base) && initFxNode(&verbVtable, &buses[b].verbN.base);
        if (!busReady) break;
        attach(&buses[b].gainN.base, &buses[b].eqN.base);
        attach(&buses[b].eqN.base, &buses[b].verbN.base);
        attach(&buses[b].verbN.base, &limiterN.base);
    }
    if (!busReady) LOGW("audio: bus effect graph failed to build; voices route straight to the endpoint");
    LOGI("audio: %d voices, %d buses%s (%.0f Hz)", NV, NB, useNull ? ", null backend" : "", (double)gSR);
}
static void stopVoice(int i) { if (i >= 0 && i < NV && voices[i].used) { ma_sound_uninit(&voices[i].s); voices[i].used = false; } }
static int playInternal(const std::string& n, float vol, float pitch, bool loop, int bus, float pan, float fadeIn, bool spatial, vec3 pos, float range) {
    if (!ok) return -1;
    auto it = data.find(n);
    if (it == data.end()) { std::vector<uint8_t> b; if (!readFile("audio/" + n + ".wav", b)) LOGW("sound not found: %s", n.c_str()); it = data.emplace(n, std::move(b)).first; if (!it->second.empty()) ma_resource_manager_register_encoded_data(ma_engine_get_resource_manager(&eng), it->first.c_str(), it->second.data(), it->second.size()); }
    if (it->second.empty()) return -1;
    bus = std::clamp(bus, 0, NB - 1);
    for (int i = 0; i < NV; i++) { auto& v = voices[i]; if (v.used && !v.loop && !ma_sound_is_playing(&v.s)) stopVoice(i); if (v.used) continue;
        if (ma_sound_init_from_file(&eng, it->first.c_str(), MA_SOUND_FLAG_DECODE | (spatial ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION), nullptr, nullptr, &v.s) != MA_SUCCESS) return -1;
        v.used = true; v.loop = loop; v.vol = vol * vol; v.bus = bus; v.spatial = spatial; v.pos = pos; v.pan = pan; v.music = false; v.fCur = 1; v.fTo = 1; v.fRate = 0; v.fStop = false;
        ma_sound_set_pitch(&v.s, pitch); ma_sound_set_looping(&v.s, loop); ma_sound_set_pan(&v.s, pan);
        if (spatial) { ma_sound_set_attenuation_model(&v.s, ma_attenuation_model_inverse); ma_sound_set_positioning(&v.s, ma_positioning_absolute); ma_sound_set_position(&v.s, pos.x, pos.y, pos.z); ma_sound_set_min_distance(&v.s, 1); ma_sound_set_max_distance(&v.s, std::max(2.f, range)); }
        if (fadeIn > 0) { v.fCur = 0; v.fTo = 1; v.fRate = 1.f / fadeIn; }
        ma_sound_set_volume(&v.s, v.vol * v.fCur);
        if (busReady) attach((ma_node_base*)&v.s, &buses[bus].gainN.base);
        ma_sound_start(&v.s);
        return i; }
    return -1;
}
int audioPlay(const std::string& n, float vol, float pitch, bool loop) { return playInternal(n, vol, pitch, loop, 0, 0, 0, false, {}, 0); }
int audioHandle(const std::string& n, float vol, float pitch, bool loop, int bus) { return playInternal(n, vol, pitch, loop, bus, 0, 0, false, {}, 0); }
int audioPlayAt(const std::string& n, float vol, float pitch, bool loop, vec3 pos, float range) { return playInternal(n, vol, pitch, loop, 0, 0, 0, true, pos, range); }
int audioPlayEx(const std::string& n, float vol, float pitch, bool loop, int bus, float pan, float fadeInSec) { return playInternal(n, vol, pitch, loop, bus, pan, fadeInSec, false, {}, 0); }
int audioPlayAtEx(const std::string& n, float vol, float pitch, bool loop, vec3 pos, float range, int bus, float fadeInSec) { return playInternal(n, vol, pitch, loop, bus, 0, fadeInSec, true, pos, range); }
void audioStopAll() { if (ok) for (int i = 0; i < NV; i++) stopVoice(i); }
void audioPause(bool p) { if (ok) { if (p) ma_engine_stop(&eng); else ma_engine_start(&eng); } }
void audioSetPos(int i, vec3 pos) { if (i >= 0 && i < NV && voices[i].used) { voices[i].pos = pos; ma_sound_set_position(&voices[i].s, pos.x, pos.y, pos.z); } }
void audioSetVolume(int i, float v) { if (i >= 0 && i < NV && voices[i].used) { voices[i].vol = v * v; ma_sound_set_volume(&voices[i].s, voices[i].vol * voices[i].fCur); } }
void audioSetPitch(int i, float p) { if (i >= 0 && i < NV && voices[i].used) ma_sound_set_pitch(&voices[i].s, p); }
void audioSetPan(int i, float p) { if (i >= 0 && i < NV && voices[i].used) { voices[i].pan = p; ma_sound_set_pan(&voices[i].s, p); } }
void audioStop(int i) { stopVoice(i); }
void audioFadeIn(int i, float sec) { if (i < 0 || i >= NV || !voices[i].used) return; auto& v = voices[i]; if (sec <= 0) { v.fCur = v.fTo = 1; v.fRate = 0; } else { v.fCur = 0; v.fTo = 1; v.fRate = 1.f / sec; v.fStop = false; } }
void audioFadeOut(int i, float sec, bool stopAfter) { if (i < 0 || i >= NV || !voices[i].used) return; auto& v = voices[i]; v.fTo = 0; v.fRate = sec > 0 ? 1.f / sec : 1e9f; v.fStop = stopAfter; }
void audioSetListener(vec3 p, vec3 f, vec3 u) { if (!ok) return; ma_engine_listener_set_position(&eng, 0, p.x, p.y, p.z); ma_engine_listener_set_direction(&eng, 0, f.x, f.y, f.z); ma_engine_listener_set_world_up(&eng, 0, u.x, u.y, u.z); }
// buses
void audioBusVol(int bus, float v) { if (bus < 0 || bus >= NB) return; buses[bus].level = v; }
float audioBusVolGet(int bus) { return (bus >= 0 && bus < NB) ? buses[bus].level : 0; }
void audioBusVerb(int bus, float wet) { if (bus >= 0 && bus < NB) buses[bus].verb = std::max(0.f, wet); }
float audioBusVerbGet(int bus) { return (bus >= 0 && bus < NB) ? buses[bus].verb : 0; }
void audioBusEq(int bus, float gainDb, float freq) { if (bus < 0 || bus >= NB) return; buses[bus].eqDb = gainDb; if (freq > 0) buses[bus].eqFreq = freq; }
float audioBusEqGet(int bus) { return (bus >= 0 && bus < NB) ? buses[bus].eqDb : 0; }
static float gMasterParam = 1;
void audioMasterSet(float v) { audioMaster = v; if (ok) ma_engine_set_volume(&eng, audioMaster * gMasterParam); }
bool audioCaptureStart() { if (!ok) return false; std::lock_guard<std::mutex> l(gCapMx); gCapBuf.clear(); gCapOn = true; return true; }
bool audioCaptureActive() { return gCapOn; }
float audioCaptureSeconds() { std::lock_guard<std::mutex> l(gCapMx); return gSR ? (float)gCapBuf.size() / (2.f * gSR) : 0; }
int audioCaptureStopSave(const std::string& rel) {
    std::vector<float> buf; { std::lock_guard<std::mutex> l(gCapMx); buf.swap(gCapBuf); gCapOn = false; }
    if (buf.empty()) return -1;
    std::string out; out.reserve(44 + buf.size() * 2);
    auto w32 = [&](uint32_t v) { for (int i = 0; i < 4; i++) out += (char)((v >> (8 * i)) & 255); };
    auto w16 = [&](uint16_t v) { out += (char)(v & 255); out += (char)((v >> 8) & 255); };
    uint32_t dataBytes = (uint32_t)buf.size() * 2;
    out += "RIFF"; w32(36 + dataBytes); out += "WAVEfmt "; w32(16); w16(1); w16(2); w32((uint32_t)gSR); w32((uint32_t)gSR * 4); w16(4); w16(16); out += "data"; w32(dataBytes);
    for (float f : buf) w16((uint16_t)(int16_t)(int)(std::clamp(f, -1.f, 1.f) * 32767.f));
    return writeText(rel, out) ? (int)(buf.size() / 2 / (size_t)gSR) : -1;
}
void audioCaptureDiscard() { std::lock_guard<std::mutex> l(gCapMx); gCapBuf.clear(); gCapOn = false; }
size_t audioCacheBytes() { size_t t = 0; for (auto& [k, v] : data) t += v.size(); return t; }
std::vector<std::pair<std::string, size_t>> audioSoundList() { std::vector<std::pair<std::string, size_t>> out; for (auto& [k, v] : data) out.push_back({k, v.size()}); return out; }
// RTPC-style parameters
static std::map<std::string, float> params;
struct ParamBind { std::string param, kind; int target; float inMin, inMax, outMin, outMax; };
static std::vector<ParamBind> binds;
void audioParamSet(const std::string& name, float v) { params[name] = v; }
float audioParamGet(const std::string& name) { auto it = params.find(name); return it == params.end() ? 0 : it->second; }
void audioParamBind(const std::string& param, const std::string& kind, int target, float inMin, float inMax, float outMin, float outMax) {
    for (auto& b : binds) if (b.param == param && b.kind == kind && b.target == target) { b.inMin = inMin; b.inMax = inMax; b.outMin = outMin; b.outMax = outMax; return; }
    binds.push_back({param, kind, target, inMin, inMax, outMin, outMax});
}
// ducking
struct DuckRule { int trigger, target; float db, attack, release, cur = 1; };
static std::vector<DuckRule> ducks;
void audioDuck(int triggerBus, int targetBus, float db, float attack, float release) {
    for (auto& d : ducks) if (d.trigger == triggerBus && d.target == targetBus) { d.db = db; d.attack = attack; d.release = release; return; }
    ducks.push_back({triggerBus, targetBus, db, attack, release, 1});
}
// snapshots
struct Snap { float level[NB], verb[NB], eq[NB]; };
static std::map<std::string, Snap> snaps;
static Snap snapFrom, snapTo; static bool snapActive = false; static float snapT = 0, snapDur = 1;
static Snap captureSnap() { Snap s; for (int b = 0; b < NB; b++) { s.level[b] = buses[b].level; s.verb[b] = buses[b].verb; s.eq[b] = buses[b].eqDb; } return s; }
void audioSnapshot(const std::string& name) { snaps[name] = captureSnap(); }
void audioApplySnapshot(const std::string& name, float fadeSec) {
    auto it = snaps.find(name); if (it == snaps.end()) { LOGW("audio: unknown snapshot '%s'", name.c_str()); return; }
    snapFrom = captureSnap(); snapTo = it->second; snapDur = fadeSec > 0 ? fadeSec : .001f; snapT = 0; snapActive = true;
}
std::vector<std::string> audioSnapshotNames() { std::vector<std::string> o; for (auto& kv : snaps) o.push_back(kv.first); return o; }
void audioSnapshotDelete(const std::string& name) { snaps.erase(name); }
bool audioSnapshotGet(const std::string& name, float level[4], float verb[4], float eq[4]) { auto it = snaps.find(name); if (it == snaps.end()) return false; for (int b = 0; b < NB; b++) { level[b] = it->second.level[b]; verb[b] = it->second.verb[b]; eq[b] = it->second.eq[b]; } return true; }
float audioBusEqFreqGet(int bus) { return (bus >= 0 && bus < NB) ? buses[bus].eqFreq : 1000.f; }
std::string audioSnapshotsJSON() { json j = json::object(); for (auto& kv : snaps) { json arr = json::array(); for (int b = 0; b < NB; b++) arr.push_back(json{{"level", kv.second.level[b]}, {"verb", kv.second.verb[b]}, {"eq", kv.second.eq[b]}}); j[kv.first] = arr; } return j.dump(2); }
int audioSnapshotsLoadJSON(const std::string& s) { json j = json::parse(s, nullptr, false); if (!j.is_object()) return 0; int n = 0; for (auto& it : j.items()) { if (!it.value().is_array()) continue; Snap sn{}; for (int b = 0; b < NB; b++) { sn.level[b] = 1; sn.verb[b] = 0; sn.eq[b] = 0; } size_t k = 0; for (auto& e : it.value()) { if (k >= (size_t)NB) break; if (e.is_object()) { sn.level[k] = e.value("level", sn.level[k]); sn.verb[k] = e.value("verb", sn.verb[k]); sn.eq[k] = e.value("eq", sn.eq[k]); } k++; } snaps[it.key()] = sn; n++; } return n; }
// music decks
static int musicCur = -1;
void audioMusic(const std::string& n, float fadeSec, float vol) {
    int nv = playInternal(n, vol, 1, true, 3, 0, 0, false, {}, 0);
    if (nv < 0) return;
    voices[nv].music = true;
    if (musicCur >= 0 && musicCur != nv) audioFadeOut(musicCur, fadeSec, true);
    audioFadeIn(nv, fadeSec);
    musicCur = nv;
}
void audioMusicStop(float fadeSec) { if (musicCur >= 0) audioFadeOut(musicCur, fadeSec, true); musicCur = -1; }
bool audioMusicPlaying() { return musicCur >= 0 && voices[musicCur].used && ma_sound_is_playing(&voices[musicCur].s); }
// events
struct Event { std::vector<std::string> sounds; int bus = 0; float volJit = 0, pitchJit = 0; };
static std::map<std::string, Event> events;
static float rnd01() { return (float)rand() / (float)RAND_MAX; }
void audioDefineEvent(const std::string& name, const std::vector<std::string>& sounds, int bus, float volJit, float pitchJit) {
    events[name] = {sounds, bus, volJit, pitchJit};
}
int audioPostEvent(const std::string& name, bool spatial, vec3 pos, float range) {
    auto it = events.find(name); if (it == events.end() || it->second.sounds.empty()) { LOGW("audio: unknown event '%s'", name.c_str()); return -1; }
    auto& ev = it->second;
    const std::string& f = ev.sounds[rand() % ev.sounds.size()];
    float vol = 1.f + (rnd01() * 2 - 1) * ev.volJit;
    float pitch = 1.f + (rnd01() * 2 - 1) * ev.pitchJit;
    return spatial ? playInternal(f, vol, pitch, false, ev.bus, 0, 0, true, pos, range) : playInternal(f, vol, pitch, false, ev.bus, 0, 0, false, {}, 0);
}
// ------------------------------------------------------------------ per-frame mixing state
static bool anyPlayingOnBus(int bus) { if (!ok) return false; for (int i = 0; i < NV; i++) if (voices[i].used && voices[i].bus == bus && voices[i].music != true && ma_sound_is_playing(&voices[i].s)) return true; return false; }
static float smoothTo(float cur, float target, float rate, float dt) { float d = target - cur; float step = rate * dt; if (fabsf(d) <= step || step <= 0) return target; return cur + (d > 0 ? step : -step); }
void audioUpdate(float dt) {
    if (!ok || dt <= 0) return;
    // snapshot tween: blend bus levels/verb/EQ toward the snapshot over snapDur
    if (snapActive) {
        snapT += dt; float k = std::min(1.f, snapT / snapDur); float e = k * k * (3 - 2 * k);
        for (int b = 0; b < NB; b++) {
            buses[b].level = snapFrom.level[b] + (snapTo.level[b] - snapFrom.level[b]) * e;
            buses[b].verb = snapFrom.verb[b] + (snapTo.verb[b] - snapFrom.verb[b]) * e;
            buses[b].eqDb = snapFrom.eq[b] + (snapTo.eq[b] - snapFrom.eq[b]) * e;
        }
        snapActive = k < 1;
    }
    // voices: fades + GC
    for (int i = 0; i < NV; i++) { auto& v = voices[i]; if (!v.used) continue;
        if (v.fRate > 0) {
            float d = v.fTo - v.fCur, step = v.fRate * dt;
            if (fabsf(d) <= step) { v.fCur = v.fTo; v.fRate = 0; if (v.fTo == 0 && v.fStop) { stopVoice(i); continue; } }
            else v.fCur += d > 0 ? step : -step;
            ma_sound_set_volume(&v.s, v.vol * v.fCur);
        }
        if (v.used && !v.loop && !v.fRate && !ma_sound_is_playing(&v.s)) stopVoice(i);
    }
    // RTPC bindings
    float masterMul = 1;
    for (int b = 0; b < NB; b++) { buses[b].paramMul = 1; buses[b].verbParam = 0; buses[b].eqDbParam = 0; }
    for (auto& bind : binds) {
        float v = audioParamGet(bind.param);
        float t = bind.inMax != bind.inMin ? std::clamp((v - bind.inMin) / (bind.inMax - bind.inMin), 0.f, 1.f) : 0;
        float out = bind.outMin + t * (bind.outMax - bind.outMin);
        if (bind.kind == "bus" && bind.target >= 0 && bind.target < NB) buses[bind.target].paramMul = out;
        else if (bind.kind == "verb" && bind.target >= 0 && bind.target < NB) buses[bind.target].verbParam = out;
        else if (bind.kind == "eq" && bind.target >= 0 && bind.target < NB) buses[bind.target].eqDbParam = out;
        else if (bind.kind == "master") masterMul = out;
    }
    gMasterParam = masterMul; ma_engine_set_volume(&eng, audioMaster * gMasterParam);
    // ducking
    float duckTgt[NB] = {1, 1, 1, 1};
    for (auto& d : ducks) {
        float target = anyPlayingOnBus(d.trigger) ? powf(10.f, d.db / 20.f) : 1.f;
        float rate = target < d.cur ? (d.attack > 0 ? 1.f / d.attack : 1e9f) : (d.release > 0 ? 1.f / d.release : 1e9f);
        d.cur = smoothTo(d.cur, target, rate, dt);
        if (d.target >= 0 && d.target < NB) duckTgt[d.target] = std::min(duckTgt[d.target], d.cur);
    }
    // buses -> nodes
    if (busReady) for (int b = 0; b < NB; b++) { auto& B = buses[b];
        float gTgt = B.level * B.paramMul * duckTgt[b];
        B.levelCur = smoothTo(B.levelCur, gTgt, std::max(gTgt, 1.f) * 14.f + 2.f, dt);
        B.gainN.gain = std::max(0.f, B.levelCur);
        B.verbCur = smoothTo(B.verbCur, std::max(0.f, B.verb + B.verbParam), 6.f, dt);
        B.verbN.wet = B.verbCur;
        B.eqDbCur = smoothTo(B.eqDbCur, B.eqDb + B.eqDbParam, 10.f, dt);
        if (fabsf(B.eqDbCur - B.eqN.gainDb) > .01f || fabsf(B.eqFreq - B.eqN.freq) > 1) { B.eqN.gainDb = B.eqDbCur; B.eqN.freq = B.eqFreq; B.eqN.dirty = true; }
        B.duck = duckTgt[b];
    }
}
}
