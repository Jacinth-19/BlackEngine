#version 450
#include "common.glsl"
layout(set = 0, binding = 1) uniform sampler2DArrayShadow tShadow; layout(set = 0, binding = 2) uniform samplerCube tEnv; layout(set = 0, binding = 3) uniform samplerCube tIrr;
layout(set = 0, binding = 10) uniform sampler2D tMirror;
layout(set = 0, binding = 6) uniform sampler3D tGiR; layout(set = 0, binding = 7) uniform sampler3D tGiG; layout(set = 0, binding = 8) uniform sampler3D tGiB; layout(set = 0, binding = 9) uniform sampler3D tGiV; // light grid: bounced red, green, blue and sky visibility, each as mean + direction
layout(set = 1, binding = 0) uniform sampler2D tAlbedo; layout(set = 1, binding = 1) uniform sampler2D tNormal; layout(set = 1, binding = 2) uniform sampler2D tORM; layout(set = 1, binding = 5) uniform sampler2D tGraph;
layout(location = 0) in vec3 vPos; layout(location = 1) in vec3 vNrm; layout(location = 2) in vec4 vTan; layout(location = 3) in vec2 vUV; layout(location = 4) in vec4 vCol; layout(location = 5) in vec3 vMR; layout(location = 6) flat in float vFlash;
layout(location = 7) flat in float vFade; // LOD cross-fade (screen-door)
layout(location = 0) out vec4 oColor; layout(location = 1) out vec4 oNormalDepth;
layout(constant_id = 0) const int PCF_TAPS = 8; layout(constant_id = 1) const bool BLEND = false; layout(constant_id = 2) const bool CUT = false;
const float PI = 3.14159265;
const vec2 POISSON[12] = vec2[](vec2(-0.326,-0.406),vec2(-0.840,-0.074),vec2(-0.696,0.457),vec2(-0.203,0.621),vec2(0.962,-0.195),vec2(0.473,-0.480),vec2(0.519,0.767),vec2(0.185,-0.893),vec2(0.507,0.064),vec2(0.896,0.412),vec2(-0.322,-0.933),vec2(-0.792,-0.598));
float cascade(int k, vec3 n, float nl, mat2 r, out float edge) {
    float tx = F.cascade[k] * 2.0 * F.params.y; vec3 p = (F.lightViewProj[k] * vec4(vPos + n * (0.01 + tx * (0.8 + 2.2 * (1.0 - nl))), 1.0)).xyz; vec2 e = abs(p.xy); edge = max(e.x, e.y); if (edge > 1.0 || p.z > 1.0) { edge = 1.0; return 1.0; }
    p.xy = p.xy * 0.5 + 0.5; float z = 0.0003 + tx * (0.6 + min(sqrt(1.0 - nl * nl) / max(nl, 0.02), 14.0)) / (100.0 + 1.5 * F.cascade[k]), w = max(0.022 / tx, 1.4) * F.params.y, s = 0.0; for (int i = 0; i < PCF_TAPS; i++) s += texture(tShadow, vec4(p.xy + r * POISSON[i] * w, float(k), p.z - z)); return s / float(PCF_TAPS);
}
float shadow(vec3 n, float nl) {
    float a = fract(52.9829189 * fract(dot(gl_FragCoord.xy + F.cascade.w * 5.588, vec2(0.06711056, 0.00583715)))) * 6.2831853; mat2 r = mat2(cos(a), sin(a), -sin(a), cos(a)); float e, s = 1.0;
    for (int k = 0; k < 3; k++) { s = cascade(k, n, nl, r, e); if (e < 0.92) return s; if (e < 1.0) { float e2; return mix(s, k < 2 ? cascade(k + 1, n, nl, r, e2) : 1.0, smoothstep(0.92, 1.0, e)); } } return 1.0;
}
float D_GGX(float nh, float a) { float a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (PI * d * d); }
float V_Smith(float nl, float nv, float a) { float a2 = a * a; return 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 1e-4); }
float D_Charlie(float nh, float r) { float i = 1.0 / max(r, 0.07), s2 = max(1.0 - nh * nh, 0.0078); return (2.0 + i) * pow(s2, i * 0.5) / (2.0 * PI); }
// Light that reached this place by way of other surfaces, and how much sky it sees. d is the direction it is wanted from; f widens or narrows the lobe.
vec4 grid(vec3 p, vec3 d, float f) { vec4 l = vec4(1.0, d * f), g; vec4 r = texture(tGiR, p), q = texture(tGiG, p), b = texture(tGiB, p), v = texture(tGiV, p); g = vec4(dot(r, l), dot(q, l), dot(b, l), dot(v, l)); return max(g, vec4(r.x, q.x, b.x, 0.0) * 0.12); }
vec3 envBRDF(vec3 f0, float r, float nv) { const vec4 c0 = vec4(-1, -0.0275, -0.572, 0.022), c1 = vec4(1, 0.0425, 1.04, -0.04); vec4 q = r * c0 + c1; float a = min(q.x * q.x, exp2(-9.28 * nv)) * q.x + q.y; vec2 ab = vec2(-1.04, 1.04) * a + q.zw; return f0 * ab.x + ab.y; }

// Batch AH: stochastic tiling - per-cell random rotation+offset, 4-corner bilinear blend
float shash(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
vec2 srot(vec2 v, float a) { float c = cos(a), s = sin(a); return mat2(c, -s, s, c) * v; }
struct StochSample { vec4 alb; vec3 nrm; vec3 orm; };
StochSample sampleStochastic(vec2 uv) {
    StochSample r;
    vec2 g = floor(uv); vec2 f = fract(uv);
    vec2 cells[4] = vec2[](g, g + vec2(1.0, 0.0), g + vec2(0.0, 1.0), g + vec2(1.0, 1.0));
    float wts[4] = float[]((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y);
    r.alb = vec4(0.0); r.nrm = vec3(0.0); r.orm = vec3(0.0);
    for (int i = 0; i < 4; i++) {
        vec2 cell = cells[i];
        float ang = shash(cell) * 6.2831853;
        vec2 off = vec2(shash(cell + 19.19), shash(cell + 47.73));
        vec2 suv = srot(uv, ang) + off;
        float w = wts[i];
        r.alb += texture(tAlbedo, suv) * w;
        vec3 tn = texture(tNormal, suv).rgb * 2.0 - 1.0;
        tn.xy = srot(tn.xy, -ang);
        r.nrm += tn * w;
        r.orm += texture(tORM, suv).rgb * w;
    }
    r.nrm = normalize(r.nrm);
    return r;
}
StochSample sampleStochasticHex(vec2 uv) { // Batch FI: pointy-top hex cells, 3-nearest-centre weighted blend
    StochSample r; r.alb = vec4(0.0); r.nrm = vec3(0.0); r.orm = vec3(0.0);
    float sz = 1.0;
    vec2 h = vec2(sz * 0.8660254, sz * 0.75);
    vec2 a = vec2(uv.x / (2.0 * h.x), uv.y / (2.0 * h.y));
    vec2 ai = floor(a); vec2 af = fract(a);
    vec3 wsum = vec3(0.0);
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        vec2 cell = ai + vec2(float(i), float(j));
        vec2 off = (mod(cell.x + cell.y, 2.0) < 1.0) ? vec2(0.0, h.y) : vec2(h.x, 0.0);
        vec2 cpos = vec2(cell.x * 2.0 * h.x, cell.y * 2.0 * h.y) + off;
        float d = distance(uv, cpos);
        float w = pow(clamp(1.0 - d / (sz * 1.15), 0.0, 1.0), 3.0);
        if (w <= 0.0001) continue;
        float ang = shash(cell * 1.7) * 6.2831853;
        vec2 soff = vec2(shash(cell + 19.19), shash(cell + 47.73)) - 0.5;
        vec2 suv = srot(uv - cpos + soff * sz, ang) + cpos;
        r.alb += texture(tAlbedo, suv) * w;
        vec3 tn = texture(tNormal, suv).rgb * 2.0 - 1.0; tn.xy = srot(tn.xy, -ang); r.nrm += tn * w;
        r.orm += texture(tORM, suv).rgb * w;
        wsum.x += w;
    }
    if (wsum.x > 1e-5) { r.alb /= wsum.x; r.nrm = normalize(r.nrm / wsum.x); r.orm /= wsum.x; }
    return r;
}
vec3 lightBRDF(vec3 N, vec3 V, vec3 L, vec3 T, vec3 alb, vec3 f0, float rough, float metal, vec3 rad, float sh) {
    float nlr = dot(N, L), nl = clamp(nlr, 0.0, 1.0); vec3 H = normalize(V + L); float nv = max(dot(N, V), 1e-3), nh = clamp(dot(N, H), 0.0, 1.0), vh = clamp(dot(V, H), 0.0, 1.0); vec3 fr = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
    if (M.mode.x == 2u) { // hair: Kajiya-Kay/Marschner-style shifted lobes over a wrapped diffuse
        float th1 = dot(normalize(T + N * 0.12), H), th2 = dot(normalize(T - N * 0.10), H); float sn1 = sqrt(max(1.0 - th1 * th1, 0.0)), sn2 = sqrt(max(1.0 - th2 * th2, 0.0));
        float s1 = pow(sn1, 180.0), s2 = pow(sn2, 26.0), s0 = pow(sn2, 6.0); float w = clamp((nlr + 0.28) / 1.28, 0.0, 1.0);
        vec3 specTint = mix(vec3(0.85, 0.80, 0.72) * 0.085, sqrt(alb) * 0.45, 0.35);
        return rad * sh * (alb / PI * w * 0.9 + (specTint * s1 + alb * 0.30 * s2 + alb * 0.15 * s0) * w); }
    if (M.mode.x == 6u) { // cloth: fibres that catch light at grazing angles, over a soft diffuse
        float w = clamp((nlr + 0.32) / 1.32, 0.0, 1.0); return rad * sh * (alb / PI * w * w + mix(vec3(0.03), sqrt(alb), 0.35) * D_Charlie(nh, clamp(rough * 1.15, 0.28, 0.75)) * nl / (4.0 * (nl + nv - nl * nv) + 1e-3)); }
    if (M.mode.x == 3u) { // eye: iris diffuse under a tight, bright wet-cornea clearcoat
        float ae = 0.028; vec3 specE = D_GGX(nh, ae) * V_Smith(nl, nv, ae) * fr * 1.7; vec3 kdE = (1.0 - fr) * (1.0 - metal);
        return rad * sh * nl * (kdE * alb / PI * 0.55 + specE); }
    float a = rough * rough; vec3 spec = D_GGX(nh, a) * V_Smith(nl, nv, a) * fr; vec3 kd = (1.0 - fr) * (1.0 - metal);
    if (M.mode.x == 1u) { // skin: wrapped, red-bleeding terminator (pre-integrated SSS look without the LUT)
        vec3 w = vec3(0.40, 0.17, 0.09); vec3 d = clamp((vec3(nlr) + w) / (1.0 + w), 0.0, 1.0); d *= d * (3.0 - 2.0 * d) * 0.4 + 0.6; vec3 s = mix(vec3(sh), sqrt(vec3(sh)) * vec3(1.0, 0.75, 0.65), 0.35);
        float back = pow(clamp(dot(V, -L) * 0.5 + 0.5, 0.0, 1.0), 4.0) * clamp(1.0 - nlr, 0.0, 1.0); /* thin-feature transmission: ears, fingers, curl of a limb */
        return rad * (kd * alb / PI * d * s + spec * nl * sh * 1.15 + alb * vec3(1.0, 0.42, 0.26) * back * sh * 0.16); }
    return rad * sh * nl * (kd * alb / PI + spec);
}
void main() {
#ifndef SHADOW
    if (vFade < 0.999) { float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); if (ign > vFade) discard; } // LOD cross-fade screen-door (IGN dither)
#endif
    vec4 tex = texture(tAlbedo, vUV); vec3 ormS = texture(tORM, vUV).rgb; vec3 nS = texture(tNormal, vUV).xyz * 2.0 - 1.0;
    if ((M.mode.y & 32u) != 0u) { StochSample ss = sampleStochasticHex(vUV); tex = ss.alb; ormS = ss.orm; nS = ss.nrm; } else if ((M.mode.y & 16u) != 0u) { StochSample ss = sampleStochastic(vUV); tex = ss.alb; ormS = ss.orm; nS = ss.nrm; } // Batch FI hex variant
    vec4 base = tex * vCol * vec4(M.base.rgb, M.base.a); vec4 graphPx = texture(tGraph, vUV); bool isG = (M.mode.y & 8u) != 0u; float gamt = isG && M.fx.x <= 0.001 ? clamp(graphPx.a, 0.0, 1.0) : 0.0; if (gamt > 0.0) base.rgb = mix(base.rgb, graphPx.rgb * vCol.rgb * M.base.rgb, gamt);
    float dissEdge = 0.0; if (M.fx.x > 0.001) { float dn = graphPx.a; if (dn < M.fx.x) discard; dissEdge = 1.0 - smoothstep(M.fx.x, M.fx.x + 0.07, dn); } /* custom dissolve: noise in graph alpha eats the surface, hot edge at the front */
    if (CUT && base.a < M.mr.w) discard; // specialised, so opaque pipelines keep early-Z / hidden surface removal
    vec3 orm = ormS; float rough = clamp(orm.g * vMR.x * M.mr.x, 0.045, 1.0), metal = clamp(orm.b * vMR.y * M.mr.y, 0.0, 1.0), ao = orm.r; if (F.mood.x > 0.001) { rough = clamp(rough * (1.0 - F.mood.x * 0.5), 0.045, 1.0); base.rgb *= (1.0 - F.mood.x * 0.10); } /* rain-wet world: darker, glossier */
    vec3 V = normalize(F.camPos.xyz - vPos), Ng = normalize(vNrm); if (((M.mode.y & 4u) != 0u || M.mode.x == 4u) && !gl_FrontFacing) Ng = -Ng; vec3 T = normalize(vTan.xyz - Ng * dot(Ng, vTan.xyz) + vec3(1e-5)), N = Ng;
    if (M.mode.z != 0u) { vec3 n = nS; n.xy *= M.emissive.w; N = normalize(T * n.x + cross(Ng, T) * vTan.w * n.y * 1.0 + Ng * max(n.z, 0.05)); }
    if (M.mr.z > 0.0 && tex.a > 0.99 && M.mode.x == 0u) { // large, faint patches hide the repeat of tiled textures
        float a = dot(textureLod(tAlbedo, vUV * 0.137 + 0.31, 3.0).rgb, vec3(0.333)), b = dot(textureLod(tAlbedo, vUV * 0.137 + 0.31, 7.0).rgb, vec3(0.333)); float q = clamp(a / max(b, 0.02), 0.6, 1.5); base.rgb *= mix(1.0, q, 0.55); rough = clamp(rough * mix(1.0, 2.0 - q, 0.35), 0.045, 1.0); }
    if (M.mode.x == 6u) { // woven threads, faded out before they get smaller than a pixel
        vec2 q = vUV * M.emissive.w * 420.0; float fd = clamp(1.0 - max(length(dFdx(q)), length(dFdy(q))) * 0.45, 0.0, 1.0); vec2 k = fract(q) - 0.5; float over = step(0.5, fract((floor(q.x) + floor(q.y)) * 0.5)); vec3 n = normalize(vec3(over > 0.5 ? vec2(k.x * 1.3, k.y * 0.3) : vec2(k.x * 0.3, k.y * 1.3), 1.0)); N = normalize(mix(N, T * n.x + cross(Ng, T) * n.y + N * n.z, fd * 0.8)); base.rgb *= mix(1.0, 0.78 + 0.35 * (1.0 - 2.0 * dot(k, k)), fd); }
    // geometric specular anti-aliasing (Tokuyoshi & Kaplanyan): keeps thin normal detail from sparkling at mobile resolutions
    vec3 dx = dFdx(N), dy = dFdy(N); float k = min(0.5 * (dot(dx, dx) + dot(dy, dy)), 0.18); rough = clamp(sqrt(sqrt(clamp(pow(rough, 4.0) + k, 0.0, 1.0))), 0.045, 1.0);
    vec3 alb = base.rgb * (1.0 - metal), f0 = mix(vec3(M.mode.x == 1u ? 0.028 : M.mode.x == 3u ? 0.055 : 0.04), base.rgb, metal), L = normalize(F.sunDir.xyz); float nv = max(dot(N, V), 1e-3); vec3 kdAlb = M.mode.x == 2u ? base.rgb : M.mode.x == 4u ? vec3(0.0) : alb;
    int dv = int(F.dbg.x + 0.5);
    if (dv != 0) { // editor Scene-view draw modes (Batch EQ): raw material inspection, no lighting/post except the normal/depth buffer still feeds SSAO/SSR
        vec3 dc;
        if (dv == 1) dc = base.rgb + M.emissive.rgb; // Unlit: albedo + emission as authored
        else if (dv == 2) dc = base.rgb; // Albedo
        else if (dv == 3) dc = N * 0.5 + 0.5; // Normals (world space, normal-mapped)
        else if (dv == 4) dc = vec3(rough); // Roughness
        else if (dv == 5) dc = vec3(metal); // Metallic
        else if (dv == 6) dc = vec3(ao); // AO (material ORM.r; not the SSAO pass)
        else if (dv == 7) dc = M.emissive.rgb; // Emission
        else { // Mipmaps: estimated mip level ramp (blue = sharp .. red = minified)
            vec2 ts = vec2(textureSize(tAlbedo, 0));
            float mip = clamp(log2(max(length(vec2(dFdx(vUV.x) * ts.x, dFdy(vUV.y) * ts.y)), 1.0)), 0.0, 12.0);
            float t = mip / 12.0;
            dc = mix(vec3(0.10, 0.10, 0.85), vec3(0.00, 0.80, 0.85), smoothstep(0.00, 0.35, t));
            dc = mix(dc, vec3(0.20, 0.90, 0.20), smoothstep(0.35, 0.60, t));
            dc = mix(dc, vec3(1.00, 0.85, 0.00), smoothstep(0.60, 0.80, t));
            dc = mix(dc, vec3(1.00, 0.10, 0.10), smoothstep(0.80, 1.00, t));
        }
        oColor = vec4(dc, base.a); oNormalDepth = vec4(N * 0.5 + 0.5, distance(F.camPos.xyz, vPos)); return;
    }
    if (M.mode.x == 7u) { vec4 mc = F.mirVP * vec4(vPos, 1.0); vec3 mir = textureLod(tMirror, mc.xy / max(mc.w, 1e-5), 0.0).rgb; oColor = vec4(F.mirP.x > 0.5 ? mir : mir * 0.15, 1.0); oNormalDepth = vec4(Ng * 0.5 + 0.5, distance(F.camPos.xyz, vPos)); return; } /* planar mirror: projective sample of the reflected render */
    if (M.mode.x == 5u) { oColor = vec4(base.rgb + M.emissive.rgb + (M.fx.z > 0.5 ? F.globals[int(M.fx.z - 0.5)].rgb * M.fx.w : vec3(0.0)), base.a); oNormalDepth = vec4(Ng * 0.5 + 0.5, distance(F.camPos.xyz, vPos)); return; }
    float sh = F.sunColor.w > 0.0 ? shadow(Ng, clamp(dot(Ng, L), 0.0, 1.0)) : 0.0; vec3 c = lightBRDF(N, V, L, T, kdAlb, f0, rough, metal, F.sunColor.rgb * PI, sh);
    for (int i = 0; i < F.counts.x; i++) { vec3 d = F.lights[i].posRadius.xyz - vPos; float r2 = dot(d, d), R = F.lights[i].posRadius.w; if (r2 > R * R) continue; float q = r2 / (R * R), att = clamp(1.0 - q * q, 0.0, 1.0); att *= att / (r2 + 0.05); c += lightBRDF(N, V, d * inversesqrt(r2), T, kdAlb, f0, rough, metal, F.lights[i].color.rgb * att * (F.lights[i].spot.w > -1.5 ? smoothstep(F.lights[i].spot.w, F.lights[i].color.w, dot(-d * inversesqrt(r2), F.lights[i].spot.xyz)) : 1.0), 1.0); }
    vec3 glassDirect = c; vec3 R = reflect(-V, N); if (M.mode.x == 2u) { R = reflect(-V, normalize(mix(N, normalize(cross(cross(T, V), T)), 0.5))); rough = max(rough, 0.55); }
    float envRough = M.mode.x == 3u ? 0.10 : rough;
    vec3 irr = texture(tIrr, N).rgb, env = textureLod(tEnv, R, sqrt(envRough) * F.params.w).rgb, eb = envBRDF(f0, envRough, nv); if (M.mode.x == 1u) irr = mix(irr, irr * vec3(1.12, 0.96, 0.90), 0.6); if (M.mode.x == 2u) eb *= 0.35; if (M.mode.x == 3u) eb *= 1.5;
    float occ = 1.0; vec3 gp = (vPos + Ng * 0.45 + V * 0.15 - F.giMin.xyz) * F.giInv.xyz; if (F.giInv.w > 0.5) { vec3 e = min(gp, 1.0 - gp); float in_ = smoothstep(0.0, 0.08, min(e.x, min(e.y, e.z)));
        if (in_ > 0.0) { // the sky only counts where it is in sight; the rest of what a surface sees is the bounced light of its surroundings
            vec4 g = grid(gp, N, 2.0), s = grid(gp + R * (2.0 * F.giInv.xyz), R, 2.0); float h = 0.5 + 0.5 * N.y, hr = 0.5 + 0.5 * R.y; irr = mix(irr, irr * clamp(g.a / (h + 0.3 * (1.0 - h)), 0.0, 1.15) + g.rgb, in_); occ = mix(1.0, clamp(s.a / (hr + 0.12), 0.0, 1.0), in_); env = env * occ + s.rgb * (1.0 - occ) * in_; } }
    float horizon = clamp(1.0 + dot(R, Ng), 0.0, 1.0), sao = clamp(pow(nv + ao, exp2(-16.0 * rough - 1.0)) - 1.0 + ao, 0.0, 1.0);
    c += (irr * kdAlb * ao + env * eb * sao * horizon * horizon) * F.params.x + M.emissive.rgb + (M.fx.z > 0.5 ? F.globals[int(M.fx.z - 0.5)].rgb * M.fx.w : vec3(0.0)); c += vec3(1.0, 0.25, 0.12) * vFlash * (0.4 + pow(1.0 - nv, 3.0) * 2.0);
    float alpha = base.a; if (isG) { float fr = pow(1.0 - nv, 2.05); float frk = M.mr.w > 0.0 ? M.mr.w : 0.45; vec3 herd = mix(vec3(0.973, 0.953, 0.914), vec3(0.941, 0.906, 0.839), fr * 0.45); base.rgb = mix(base.rgb, herd * vCol.rgb * M.base.rgb, fr * frk * (0.35 + 0.65 * gamt)); alpha = clamp(mix(alpha, clamp(mix(0.42, 0.86, fr) + 0.03, 0.36, 0.94), gamt), 0.0, 1.0); } if (M.mode.x == 4u) { // glass: reflections keep full strength, transmission stays clear
        float fr = 0.04 + 0.96 * pow(1.0 - nv, 5.0); c = glassDirect + env * fr * F.params.x + base.rgb * irr * 0.03 * F.params.x + vec3(1.0, 0.25, 0.12) * vFlash; alpha = clamp(fr + base.a * 0.45 + dot(glassDirect, vec3(0.1)), 0.05, 1.0); c /= alpha; }
    c += vec3(1.0, 0.42, 0.12) * dissEdge * M.fx.y * 1.6;
    oColor = vec4(min(c, vec3(60.0)), alpha); oNormalDepth = vec4(N * 0.5 + 0.5, distance(F.camPos.xyz, vPos));
}
