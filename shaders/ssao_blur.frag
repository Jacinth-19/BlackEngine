#version 450
// Batch AE: edge-aware (bilateral) blur for the half-res SSAO buffer.
// Weights come from the ND target's linear distance so occlusion does not
// bleed across depth discontinuities.
layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(binding = 0) uniform sampler2D tAO;
layout(binding = 1) uniform sampler2D tND;

layout(push_constant) uniform PC {
    vec4 tex; // ao texel x/y, strength, pad
} pc;

float bw(float d, float dc) {
    return exp(-abs(d - dc) * 3.0 / (0.12 + dc * 0.22));
}

void main() {
    float dc = texture(tND, inUV).a;
    vec2 px = pc.tex.xy;
    float sum = texture(tAO, inUV).r;
    float wsum = 1.0;
    vec2 offs[8] = vec2[](vec2(1,0), vec2(-1,0), vec2(0,1), vec2(0,-1),
                          vec2(1,1), vec2(-1,-1), vec2(1,-1), vec2(-1,1));
    for (int i = 0; i < 8; i++) {
        float sw = i < 4 ? 0.85 : 0.55;
        vec2 uv = inUV + offs[i] * px;
        float w = sw * bw(texture(tND, uv).a, dc);
        sum += texture(tAO, uv).r * w;
        wsum += w;
    }
    // second ring for a wider footprint at half res
    vec2 offs2[4] = vec2[](vec2(2,0), vec2(-2,0), vec2(0,2), vec2(0,-2));
    for (int i = 0; i < 4; i++) {
        vec2 uv = inUV + offs2[i] * px;
        float w = 0.4 * bw(texture(tND, uv).a, dc);
        sum += texture(tAO, uv).r * w;
        wsum += w;
    }
    float v = sum / wsum;
    outColor = vec4(v, v, v, 1.0);
}
