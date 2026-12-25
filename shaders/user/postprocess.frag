#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(binding = 0) uniform sampler2D inputTexture;
layout(binding = 2) uniform sampler2D tAO; // Batch AE: SSAO visibility (binding 1 = bloomTex)
layout(binding = 3) uniform sampler2D tSSR; // Batch AF: premultiplied screen-space reflection

layout(push_constant) uniform PushConstants {
    float bloomThreshold;
    float bloomIntensity;
    float saturation;
    float contrast;
    vec3 tintColor;
    float vignetteStrength;
    float exposureScale; // Unity 7 Physical Exposure (EV 13.8)
    float glitch;
    float glitchTime;
    float grain;
    float ca;
} pc;

vec3 ACESFilm(vec3 x) {
    float a = 2.51f;
    float b = 0.03f;
    float c = 2.43f;
    float d = 0.59f;
    float e = 0.14f;
    return clamp((x*(a*x+b))/(x*(c*x+d)+e), 0.0f, 1.0f);
}

void main() {
    // 1. ZZZ Urban Chromatic Aberration
    vec2 centeredUV = inUV - 0.5;
    float dist = dot(centeredUV, centeredUV);
    vec2 caOffset = centeredUV * dist * (pc.ca + pc.glitch * 0.02);
    vec2 guv = inUV; float gband = 0.0;
    if (pc.glitch > 0.001) { // interactive glitch: horizontal slice tears, RGB fringing, static, occasional burst
        float slice = floor(inUV.y * 28.0);
        float fr = fract(sin(slice * 127.1 + floor(pc.glitchTime * 18.0) * 311.7) * 43758.5453);
        gband = step(1.0 - pc.glitch * 0.55, fr);
        float burst = step(0.97, fract(sin(floor(pc.glitchTime * 18.0) * 269.5) * 28001.8));
        guv += vec2((fr - 0.5) * 0.09 * pc.glitch * gband * (1.0 + burst * 2.0), (fract(fr * 7.31) - 0.5) * (0.004 + burst * 0.02) * pc.glitch);
    }
    float r = texture(inputTexture, guv + caOffset).r;
    float g = texture(inputTexture, guv).g;
    float b = texture(inputTexture, guv - caOffset).b;
    vec3 color = vec3(r, g, b) * texture(tAO, inUV).r + texture(tSSR, inUV).rgb;
    if (pc.glitch > 0.001 && gband > 0.5) {
        float nz = fract(sin(dot(inUV * vec2(1234.5, 987.6) + floor(pc.glitchTime * 18.0) * 61.7, vec2(12.9898, 78.233))) * 43758.5453);
        color += (nz - 0.5) * 0.22 * pc.glitch;
    }
    
    // Unity 7 Physical Exposure Normalization
    float expScale = clamp(pc.exposureScale, 0.90, 1.20);
    color *= expScale;
    
    // 2. Multi-sample Dreamy Anime Bloom Glow
    vec2 texel = 1.0 / textureSize(inputTexture, 0);
    vec3 bloomSum = vec3(0.0);
    float bloomWeight = 0.0;
    
    for (int x = -2; x <= 2; ++x) {
        for (int y = -2; y <= 2; ++y) {
            vec3 s = texture(inputTexture, inUV + vec2(x, y) * texel * 2.2).rgb;
            vec3 overBright = max(s * expScale - vec3(pc.bloomThreshold), vec3(0.0));
            bloomSum += overBright;
            bloomWeight += 1.0;
        }
    }
    vec3 bloom = (bloomSum / bloomWeight) * pc.bloomIntensity * 1.8;
    color += bloom;
    
    // 3. ACES Tone Mapping
    color = ACESFilm(color);
    
    // 4. ZZZ Anime Color Grading (Vibrancy & Contrast)
    float gray = dot(color, vec3(0.299, 0.587, 0.114));
    color = mix(vec3(gray), color, pc.saturation);
    
    // Filmic S-Curve with lifted shadows (prevents crushed blacks)
    color = pow(color, vec3(0.92));
    color = (color - 0.5) * pc.contrast + 0.5;
    color = clamp(color, 0.0, 1.0);
    
    // Warm key / cool shadow split tint
    color *= pc.tintColor;
    
    // 5. Subtle Vignette
    vec2 vigCoord = inUV * (1.0 - inUV.yx);
    float vig = vigCoord.x * vigCoord.y * 16.0;
    vig = clamp(pow(vig, pc.vignetteStrength), 0.0, 1.0);
    color *= vig;
    
    // Subtle animated film grain, stronger in the shadows (quantized to the frame number, as before glitchTime existed)
    float grainFrame = floor(pc.glitchTime * 60.0 + 0.5);
    float grain = fract(sin(dot(gl_FragCoord.xy + vec2(mod(grainFrame, 3600.0) * 0.731, mod(grainFrame, 3600.0) * 0.317), vec2(12.9898, 78.233))) * 43758.5453);
    float luma0 = dot(color, vec3(0.299, 0.587, 0.114));
    color += (grain - 0.5) * 0.032 * pc.grain * (0.35 + 0.65 * (1.0 - luma0));

    outColor = vec4(color, 1.0);
}
