// Assets-thumbnail text rasterization, isolated in its own TU on purpose:
// stb_truetype's embedded rect-pack fallback clashes with Dear ImGui's
// forward-declared stbrp types (imgui_internal.h) when both land in the
// editor's main TU. Here there are no ImGui headers, so the self-contained
// single-header implementation works as-is.
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace blk {

static int ttAdv(stbtt_fontinfo& f, float scale, unsigned char cp) {
    int aw = 0, ls = 0;
    stbtt_GetCodepointHMetrics(&f, cp, &aw, &ls);
    return int(std::ceil(aw * scale));
}

// Renders the first lines of `text` like a tiny code editor (line numbers,
// comment/string tinting) into an RGBA8 buffer of outW x outH. Internally
// rasterizes at 2x and box-downscales for clean glyphs. Returns false when
// the font bytes are unusable or the text has no non-empty lines.
bool thumbRenderText(const std::vector<uint8_t>& fontBytes, const std::string& text, int outW, int outH, std::vector<uint8_t>& outPx) {
    if (fontBytes.empty() || outW <= 0 || outH <= 0) return false;
    static stbtt_fontinfo font;
    static bool fontOk = false, fontTried = false;
    static std::vector<uint8_t> keepBytes;
    if (!fontTried) {
        fontTried = true;
        keepBytes = fontBytes;
        fontOk = stbtt_InitFont(&font, keepBytes.data(), 0) != 0;
    }
    if (!fontOk) return false;

    std::vector<std::string> lines;
    {
        std::istringstream ss(text);
        std::string ln;
        bool started = false;
        while (std::getline(ss, ln)) {
            if (!ln.empty() && ln.back() == '\r') ln.pop_back();
            if (!started && ln.find_first_not_of(" \t") == std::string::npos) continue;
            started = true;
            lines.push_back(ln);
            if (lines.size() >= 15) break;
        }
    }
    if (lines.empty()) return false;

    const int SW = outW * 2, SH = outH * 2;
    std::vector<uint8_t> big((size_t)SW * SH * 4);
    auto pxSet = [&](int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        if (x < 0 || y < 0 || x >= SW || y >= SH) return;
        uint8_t* p = &big[((size_t)y * SW + x) * 4];
        if (a == 255) { p[0] = r; p[1] = g; p[2] = b; p[3] = 255; }
        else { float t = a / 255.f; p[0] = uint8_t(p[0] * (1 - t) + r * t); p[1] = uint8_t(p[1] * (1 - t) + g * t); p[2] = uint8_t(p[2] * (1 - t) + b * t); }
    };
    for (int i = 0; i < SW * SH; i++) { big[i * 4 + 0] = 20; big[i * 4 + 1] = 22; big[i * 4 + 2] = 27; big[i * 4 + 3] = 255; }

    float scale = stbtt_ScaleForPixelHeight(&font, 15);
    int lineH = 19, base0 = 23;
    for (size_t li = 0; li < lines.size(); li++) {
        int baseline = base0 + (int)li * lineH;
        if (baseline > SH - 4) break;
        // line number, dim grey, right-aligned before the gutter
        char nb[16];
        snprintf(nb, sizeof nb, "%zu", li + 1);
        int nwd = 0;
        for (const char* p = nb; *p; p++) nwd += ttAdv(font, scale, (unsigned char)*p);
        int nx = 30 - nwd;
        for (const char* p = nb; *p; p++) {
            int gw = 0, gh = 0, xo = 0, yo = 0;
            unsigned char* bm = stbtt_GetCodepointBitmap(&font, 0, scale, (unsigned char)*p, &gw, &gh, &xo, &yo);
            if (bm) {
                for (int yy = 0; yy < gh; yy++) for (int xx = 0; xx < gw; xx++) { uint8_t a = bm[yy * gw + xx]; if (a) pxSet(nx + xo + xx, baseline + yo + yy, 100, 105, 115, a); }
                stbtt_FreeBitmap(bm, 0);
            }
            nx += ttAdv(font, scale, (unsigned char)*p);
        }
        // code text
        float penx = 40;
        const std::string& ln = lines[li];
        bool inStr = false;
        char qc = 0;
        for (size_t ci = 0; ci < ln.size(); ci++) {
            unsigned char cp = (unsigned char)ln[ci];
            if (cp == '\t') { penx += ttAdv(font, scale, ' ') * 4; continue; }
            bool comment = !inStr && cp == '-' && ci + 1 < ln.size() && ln[ci + 1] == '-';
            uint8_t cr = 205, cg = 212, cb = 224;
            if (comment) { cr = 105; cg = 155; cb = 115; }
            else if (inStr) { cr = 225; cg = 175; cb = 115; }
            if (!inStr && (cp == '"' || cp == '\'')) { inStr = true; qc = (char)cp; }
            else if (inStr && cp == (unsigned char)qc) inStr = false;
            int gw = 0, gh = 0, xo = 0, yo = 0;
            unsigned char* bm = stbtt_GetCodepointBitmap(&font, 0, scale, cp, &gw, &gh, &xo, &yo);
            if (bm) {
                for (int yy = 0; yy < gh; yy++) for (int xx = 0; xx < gw; xx++) { uint8_t a = bm[yy * gw + xx]; if (a) pxSet((int)penx + xo + xx, baseline + yo + yy, cr, cg, cb, a); }
                stbtt_FreeBitmap(bm, 0);
            }
            penx += ttAdv(font, scale, cp);
            if (penx > SW - 24) break;
        }
    }
    outPx.assign((size_t)outW * outH * 4, 0);
    for (int y = 0; y < outH; y++) for (int x = 0; x < outW; x++) {
        const uint8_t* a = &big[((size_t)(y * 2) * SW + x * 2) * 4];
        const uint8_t* b = &big[((size_t)(y * 2) * SW + x * 2 + 1) * 4];
        const uint8_t* c = &big[((size_t)(y * 2 + 1) * SW + x * 2) * 4];
        const uint8_t* d = &big[((size_t)(y * 2 + 1) * SW + x * 2 + 1) * 4];
        uint8_t* o = &outPx[((size_t)y * outW + x) * 4];
        for (int k = 0; k < 4; k++) o[k] = uint8_t((a[k] + b[k] + c[k] + d[k] + 2) / 4);
    }
    return true;
}

} // namespace blk
