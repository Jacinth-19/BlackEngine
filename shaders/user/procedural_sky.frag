#version 450

layout(push_constant) uniform PushConstants {
    mat4 invViewProj;
    vec3 sunDir;
    float time;
    float cloud; // weather cloud cover 0..1 (0 = legacy look, golden-safe)
} pc;

layout(location = 0) in vec3 inRayDir;
layout(location = 0) out vec4 outColor;

const float PI = 3.14159265359;

float hash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i + vec2(0.0, 0.0)), hash(i + vec2(1.0, 0.0)), f.x),
               mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    for (int i = 0; i < 5; i++) {
        v += a * noise(p);
        p = p * 2.15 + vec2(1.7, 9.2);
        a *= 0.5;
    }
    return v;
}

// Procedural starfield for nighttime
float starfield(vec3 dir) {
    vec2 uv = dir.xz / (abs(dir.y) + 0.18) * 12.0;
    vec2 grid = floor(uv);
    vec2 f = fract(uv) - 0.5;
    float h = hash(grid);
    if (h > 0.94) {
        float size = (h - 0.94) * 16.0;
        float twinkle = sin(pc.time * 3.0 + h * 62.8) * 0.4 + 0.6;
        float dist = length(f);
        return smoothstep(0.08 * size, 0.0, dist) * twinkle;
    }
    return 0.0;
}

void main() {
    vec3 dir = normalize(inRayDir);
    vec3 sunDir = normalize(pc.sunDir);
    float cosTheta = dot(dir, sunDir);

    float sunY = sunDir.y; // Sun elevation: >0 is day, <0 is night
    float dayFactor = clamp((sunY + 0.15) / 0.40, 0.0, 1.0); // 0 = night, 1 = full day
    float sunsetFactor = clamp(1.0 - abs(sunY - 0.05) * 4.0, 0.0, 1.0); // peak around sunY=0.05

    // =========================================================================
    // DAY SKY PALETTE (Arknights: Endfield Talos-II Midday)
    // =========================================================================
    vec3 dayZenith   = vec3(0.16, 0.26, 0.40);
    vec3 dayMid      = vec3(0.32, 0.48, 0.62);
    vec3 dayLower    = vec3(0.62, 0.72, 0.82);
    vec3 dayHorizon  = vec3(0.98, 0.74, 0.48);

    // =========================================================================
    // SUNSET / TWILIGHT PALETTE (Fiery Amber & Dusky Magenta)
    // =========================================================================
    vec3 setZenith   = vec3(0.12, 0.10, 0.28);
    vec3 setMid      = vec3(0.48, 0.22, 0.38);
    vec3 setLower    = vec3(0.85, 0.38, 0.25);
    vec3 setHorizon  = vec3(1.15, 0.55, 0.18);

    // =========================================================================
    // NIGHT SKY PALETTE (Deep Talos-II Starry Cyan-Indigo)
    // =========================================================================
    vec3 nightZenith = vec3(0.015, 0.025, 0.065);
    vec3 nightMid    = vec3(0.030, 0.050, 0.110);
    vec3 nightLower  = vec3(0.050, 0.085, 0.160);
    vec3 nightHorizon= vec3(0.080, 0.140, 0.220); // Aurora / celestial horizon glow

    float elevation = clamp(dir.y, 0.0, 1.0);

    // Blend palettes based on dayFactor and sunsetFactor
    vec3 curZenith = mix(nightZenith, mix(dayZenith, setZenith, sunsetFactor * 0.7), dayFactor);
    vec3 curMid    = mix(nightMid,    mix(dayMid,    setMid,    sunsetFactor * 0.8), dayFactor);
    vec3 curLower  = mix(nightLower,  mix(dayLower,  setLower,  sunsetFactor * 0.85), dayFactor);
    vec3 curHorizon= mix(nightHorizon,mix(dayHorizon,setHorizon,sunsetFactor * 0.95), dayFactor);

    // Atmospheric height gradient
    vec3 baseSky = mix(curLower, curMid, smoothstep(0.02, 0.45, elevation));
    baseSky = mix(baseSky, curZenith, smoothstep(0.40, 0.98, elevation));

    float horizonGlow = pow(1.0 - elevation, 2.5);
    vec3 sky = mix(baseSky, curHorizon, horizonGlow * 0.75);

    // =========================================================================
    // NIGHT STARS & CELESTIAL PHENOMENA
    // =========================================================================
    if (dayFactor < 0.65 && dir.y > 0.05) {
        float stars = starfield(dir);
        float starIntensity = (1.0 - dayFactor) * smoothstep(0.05, 0.25, dir.y) * (1.0 - pc.cloud);
        vec3 starColor = mix(vec3(0.9, 0.95, 1.0), vec3(1.0, 0.85, 0.6), hash(floor(dir.xz * 30.0)));
        sky += stars * starColor * starIntensity * 1.5;
    }

    // =========================================================================
    // TALOS-II ORBITAL RING (Glowing in Day, Luminescent at Night)
    // =========================================================================
    vec3 ringNormal = normalize(vec3(0.35, 0.88, 0.32));
    float ringPlaneDist = abs(dot(dir, ringNormal));
    if (dir.y > 0.05 && ringPlaneDist < 0.065) {
        float ringEdge = smoothstep(0.065, 0.025, ringPlaneDist);
        float lanePattern = sin(ringPlaneDist * 380.0) * 0.5 + 0.5;
        vec3 ringDayColor = mix(vec3(0.85, 0.92, 1.05), vec3(1.1, 0.95, 0.75), max(cosTheta, 0.0));
        vec3 ringNightColor = vec3(0.35, 0.75, 1.10) * 1.35; // Luminescent night ring
        vec3 ringColor = mix(ringNightColor, ringDayColor, dayFactor);
        
        float ringLit = smoothstep(-0.3, 0.4, dot(dir, sunDir));
        float ringIntensity = mix(0.85, 0.48 * (0.35 + 0.65 * ringLit), dayFactor);
        sky = mix(sky, ringColor, ringEdge * ringIntensity * (0.7 + 0.3 * lanePattern));
    }

    // =========================================================================
    // MOON / CELESTIAL MEGASPHERE AT NIGHT
    // =========================================================================
    vec3 moonDir = normalize(vec3(-sunDir.x, max(-sunDir.y, 0.3), -sunDir.z));
    float cosMoon = dot(dir, moonDir);
    if (dayFactor < 0.45 && cosMoon > 0.995) {
        float moonDisc = smoothstep(0.9985, 0.9994, cosMoon);
        vec3 moonColor = vec3(1.6, 1.8, 2.2); // Glowing pale cyan moon
        float moonCorona = pow(max(cosMoon, 0.0), 32.0) * 0.45 * (1.0 - dayFactor);
        sky += moonCorona * vec3(0.4, 0.7, 1.0);
        sky = mix(sky, moonColor, moonDisc * (1.0 - dayFactor) * (1.0 - pc.cloud));
    }

    // =========================================================================
    // WINDBLOWN CLOUDS
    // =========================================================================
    if (dir.y > 0.02 && dir.y < 0.65) {
        vec2 cloudUV = dir.xz / (dir.y + 0.16) * 0.42 + vec2(pc.time * 0.006, pc.time * 0.001);
        vec2 warp = vec2(fbm(cloudUV), fbm(cloudUV + vec2(4.3, 1.7)));
        float cloudDensity = fbm(cloudUV * 1.5 + warp * 0.35);
        
        float cloudMask = smoothstep(mix(0.48, 0.28, pc.cloud), mix(0.62, 0.45, pc.cloud), cloudDensity);
        if (cloudMask > 0.001) {
            float sunStep = smoothstep(0.52, 0.66, cloudDensity + warp.x * 0.15);
            vec3 cloudDayLit = vec3(1.05, 0.98, 0.90);
            vec3 cloudSetLit = vec3(1.15, 0.58, 0.35);
            vec3 cloudNightLit = vec3(0.08, 0.12, 0.18);
            
            vec3 cloudLit = mix(cloudNightLit, mix(cloudDayLit, cloudSetLit, sunsetFactor), dayFactor);
            vec3 cloudShadow = mix(vec3(0.03, 0.05, 0.08), mix(vec3(0.42, 0.48, 0.58), vec3(0.52, 0.28, 0.35), sunsetFactor), dayFactor);
            vec3 cloudCol = mix(cloudShadow, cloudLit, sunStep);
            
            float fade = smoothstep(0.02, 0.10, dir.y) * smoothstep(0.65, 0.45, dir.y);
            sky = mix(sky, cloudCol, cloudMask * fade * mix(0.85, 1.0, pc.cloud));
        }
    }

    sky = mix(sky, mix(vec3(0.16, 0.18, 0.22), vec3(0.42, 0.45, 0.50), dayFactor), pc.cloud * 0.35); // overcast wash
    // =========================================================================
    // SUN DISC & CORONA (Only when sun is above horizon)
    // =========================================================================
    if (sunY > -0.08) {
        float sunDisc = smoothstep(0.9990, 0.9997, cosTheta);
        vec3 sunBaseColor = mix(vec3(3.2, 1.4, 0.6), vec3(3.2, 2.9, 2.3), smoothstep(0.0, 0.3, sunY));
        float innerCorona = pow(max(cosTheta, 0.0), mix(24.0, 48.0, smoothstep(0.0, 0.3, sunY))) * 1.1;
        vec3 coronaCol = mix(vec3(1.2, 0.55, 0.2), vec3(1.0, 0.92, 0.78), smoothstep(0.0, 0.3, sunY));
        
        float sunAlpha = smoothstep(-0.08, 0.05, sunY) * (1.0 - pc.cloud * 0.92);
        sky += innerCorona * coronaCol * sunAlpha;
        sky = mix(sky, sunBaseColor, sunDisc * sunAlpha);
    }

    // Horizon blend below ground
    if (dir.y < 0.0) {
        vec3 groundNight = vec3(0.04, 0.06, 0.09);
        vec3 groundDay   = mix(vec3(0.55, 0.58, 0.64), vec3(0.85, 0.65, 0.48), max(cosTheta * 0.5 + 0.5, 0.0));
        vec3 groundHaze  = mix(groundNight, groundDay, dayFactor);
        float t = clamp(-dir.y * 3.0, 0.0, 1.0);
        sky = mix(sky, groundHaze, t);
    }

    outColor = vec4(sky, 1.0);
}
