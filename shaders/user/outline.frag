#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(binding = 0) uniform sampler2D sceneColor;
layout(binding = 1) uniform sampler2D normalDepthTex;
layout(binding = 2) uniform sampler2D shadowMap;

layout(push_constant) uniform PushConstants {
    mat4 invViewProj;
    mat4 lightViewProj;
    vec3 cameraPos;
    float time;
    vec3 lightDir;
    float lightIntensity;
    vec3 lightColor;
    float outlineThickness;
    vec2 texelSize;
    float depthThreshold;
    float normalThreshold;
    vec3 outlineColor;
    float gtaoIntensity;
    float ssrIntensity;
    float fogDensity;
    float exposureScale;
    float pad0;
} pc;

vec3 reconstructWorldPos(vec2 uv, float linearDepth) {
    vec4 ndc = vec4(uv.x * 2.0 - 1.0, (1.0 - uv.y) * 2.0 - 1.0, 0.5, 1.0);
    vec4 world = pc.invViewProj * ndc;
    world /= world.w;
    vec3 ray = normalize(world.xyz - pc.cameraPos);
    return pc.cameraPos + ray * linearDepth;
}

// =========================================================================
// UNITY 7 FEATURE 1: GROUND TRUTH AMBIENT OCCLUSION (GTAO)
// =========================================================================
float calculateGTAO(vec2 uv, vec3 normal, float linearDepth) {
    if (linearDepth > 45.0) return 1.0;
    
    vec2 texel = pc.texelSize * 2.0;
    float occlusion = 0.0;
    float totalSamples = 0.0;
    
    const vec2 sliceDirs[4] = vec2[](
        vec2(1.0, 0.0),
        vec2(0.7071, 0.7071),
        vec2(0.0, 1.0),
        vec2(-0.7071, 0.7071)
    );
    
    for (int d = 0; d < 4; ++d) {
        vec2 dir = sliceDirs[d];
        for (int step = 1; step <= 3; ++step) {
            float dist = float(step) * 2.2;
            vec2 sUV1 = uv + dir * texel * dist;
            vec2 sUV2 = uv - dir * texel * dist;
            
            vec4 nd1 = texture(normalDepthTex, sUV1);
            vec4 nd2 = texture(normalDepthTex, sUV2);
            
            float diff1 = linearDepth - nd1.w;
            float diff2 = linearDepth - nd2.w;
            
            if (diff1 > 0.03 && diff1 < 0.75) {
                occlusion += (1.0 - (diff1 / 0.75));
            }
            if (diff2 > 0.03 && diff2 < 0.75) {
                occlusion += (1.0 - (diff2 / 0.75));
            }
            totalSamples += 2.0;
        }
    }
    
    float normAO = (occlusion / totalSamples);
    return clamp(1.0 - (normAO * pc.gtaoIntensity * 0.75), 0.70, 1.0);
}

// =========================================================================
// UNITY 7 FEATURE 2: VOLUMETRIC FOG & ATMOSPHERIC LIGHT SHAFTS (GOD RAYS)
// =========================================================================
vec4 calculateVolumetricFog(vec3 worldPos, vec3 cameraPos, float linearDepth) { // Batch AG: rgb = inscatter, a = optical depth
    vec3 rayDir = worldPos - cameraPos;
    float maxDist = (linearDepth > 45.0) ? 22.0 : min(length(rayDir), 22.0);
    rayDir = normalize(rayDir);
    
    int steps = 16;
    float stepSize = maxDist / float(steps);
    vec3 fogAccum = vec3(0.0);
    float transmittance = 1.0;
    float opticalDepth = 0.0;
    
    vec3 L = normalize(pc.lightDir);
    float cosTheta = dot(rayDir, L);
    float g = 0.35;
    float phase = (1.0 - g * g) / (4.0 * 3.1415926 * pow(1.0 + g * g - 2.0 * g * cosTheta, 1.5));
    
    for (int i = 1; i <= steps; ++i) {
        vec3 p = cameraPos + rayDir * (float(i) * stepSize);
        float heightFactor = exp(-max(p.y - 0.2, 0.0) * 0.40);
        
        vec4 lightClip = pc.lightViewProj * vec4(p, 1.0);
        vec3 proj = lightClip.xyz / lightClip.w;
        proj.xy = proj.xy * 0.5 + 0.5;
        
        float inLight = 0.0;
        if (proj.x >= 0.0 && proj.x <= 1.0 && proj.y >= 0.0 && proj.y <= 1.0 && proj.z <= 1.0) {
            float depth = texture(shadowMap, proj.xy).r;
            inLight = (proj.z - 0.0035 <= depth) ? 1.0 : 0.0;
        }
        
        float d = pc.fogDensity * 0.035 * heightFactor * stepSize;
        opticalDepth += d;
        fogAccum += transmittance * pc.lightColor * inLight * phase * d * 7.0;
        transmittance *= exp(-d);
    }
    
    return vec4(fogAccum, opticalDepth);
}

// =========================================================================
// UNITY 7 FEATURE 3: SCREEN SPACE REFLECTIONS (SSR)
// =========================================================================
vec3 calculateSSR(vec2 uv, vec3 normal, vec3 worldPos, vec3 cameraPos, float linearDepth) {
    if (normal.y < 0.75 || linearDepth > 24.0 || pc.ssrIntensity <= 0.01) {
        return vec3(0.0);
    }
    
    vec3 V = normalize(worldPos - cameraPos);
    vec3 R = reflect(V, normal);
    
    vec3 rayStart = worldPos + normal * 0.04;
    vec3 reflColor = vec3(0.0);
    float reflConfidence = 0.0;
    
    mat4 viewProj = inverse(pc.invViewProj);
    
    int ssrSteps = 12;
    float stepSize = 0.25;
    for (int i = 1; i <= ssrSteps; ++i) {
        vec3 samplePos = rayStart + R * (float(i) * stepSize);
        vec3 toSample = samplePos - cameraPos;
        float sampleDist = length(toSample);
        
        vec4 clip = viewProj * vec4(samplePos, 1.0);
        vec3 ndc = clip.xyz / clip.w;
        vec2 sUV = ndc.xy * 0.5 + 0.5;
        sUV.y = 1.0 - sUV.y;
        
        if (sUV.x < 0.02 || sUV.x > 0.98 || sUV.y < 0.02 || sUV.y > 0.98) break;
        
        vec4 nd = texture(normalDepthTex, sUV);
        float bufDepth = nd.w;
        
        if (sampleDist >= bufDepth && (sampleDist - bufDepth) < 0.45) {
            vec3 hitColor = texture(sceneColor, sUV).rgb;
            vec2 edgeFade = min(sUV, 1.0 - sUV);
            float fade = smoothstep(0.0, 0.12, min(edgeFade.x, edgeFade.y));
            reflColor = hitColor;
            reflConfidence = fade * 0.50;
            break;
        }
    }
    
    float NdotV = max(dot(normal, -V), 0.0);
    float fresnel = 0.04 + 0.96 * pow(1.0 - NdotV, 5.0);
    return reflColor * reflConfidence * fresnel * pc.ssrIntensity * 0.35;
}

void main() {
    vec4 baseColor = texture(sceneColor, inUV);
    vec4 centerND = texture(normalDepthTex, inUV);
    vec3 normal = normalize(centerND.xyz * 2.0 - 1.0);
    float linearDepth = centerND.w;
    vec3 worldPos = reconstructWorldPos(inUV, linearDepth);
    
    // 1. Unity 7 Ground Truth Ambient Occlusion (GTAO)
    float gtao = calculateGTAO(inUV, normal, linearDepth);
    vec3 color = baseColor.rgb * gtao;
    
    // 2. Unity 7 Screen Space Reflections (SSR)
    vec3 ssr = calculateSSR(inUV, normal, worldPos, pc.cameraPos, linearDepth);
    color += ssr;
    
    // 3. Unity 7 Volumetric Fog & Atmospheric Light Shafts
    vec4 volFog = calculateVolumetricFog(worldPos, pc.cameraPos, linearDepth);
    color = color * exp(-volFog.a) + volFog.rgb; // front-to-back: extinct attenuated scene + inscatter
    
    // 4. Sobel Depth & Normal Line Art Outline (Tuned for Clean Anime Characters)
    vec2 offset = pc.texelSize * (pc.outlineThickness * 0.90);
    vec4 nd[9];
    int idx = 0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            nd[idx++] = texture(normalDepthTex, inUV + vec2(x, y) * offset);
        }
    }
    
    vec3 normalGx = (-1.0 * nd[0].xyz + 1.0 * nd[2].xyz) +
                    (-2.0 * nd[3].xyz + 2.0 * nd[5].xyz) +
                    (-1.0 * nd[6].xyz + 1.0 * nd[8].xyz);
    vec3 normalGy = (-1.0 * nd[0].xyz - 2.0 * nd[1].xyz - 1.0 * nd[2].xyz) +
                    ( 1.0 * nd[6].xyz + 2.0 * nd[7].xyz + 1.0 * nd[8].xyz);
    float normalEdge = sqrt(dot(normalGx, normalGx) + dot(normalGy, normalGy));
    
    float depthGx = (-1.0 * nd[0].w + 1.0 * nd[2].w) +
                    (-2.0 * nd[3].w + 2.0 * nd[5].w) +
                    (-1.0 * nd[6].w + 1.0 * nd[8].w);
    float depthGy = (-1.0 * nd[0].w - 2.0 * nd[1].w - 1.0 * nd[2].w) +
                    ( 1.0 * nd[6].w + 2.0 * nd[7].w + 1.0 * nd[8].w);
    float cDepth = max(linearDepth, 0.1);
    float depthEdge = sqrt(depthGx * depthGx + depthGy * depthGy) / (cDepth * 0.18 + 0.12);
    
    // Clean anime silhouette edges: ignore minor internal polygon creases
    float edgeDepth = smoothstep(1.15, 1.65, depthEdge);
    float edgeNormal = smoothstep(1.35, 1.85, normalEdge);
    if (cDepth > 75.0) {
        edgeDepth = 0.0;
        edgeNormal = 0.0;
    }
    float edge = clamp(edgeDepth * 0.95 + edgeNormal * 0.45, 0.0, 1.0);
    
    // 5. Unity 7 Stencil Silhouette X-Ray Mask
    float silhouetteGlow = smoothstep(0.70, 0.95, edgeDepth) * (1.0 - smoothstep(0.85, 0.99, edgeDepth));
    vec3 xRayCyan = vec3(0.0, 0.85, 1.0);
    vec3 inkColor = mix(pc.outlineColor, xRayCyan, silhouetteGlow * 0.40);
    
    vec3 finalColor = mix(color, inkColor, edge);
    outColor = vec4(finalColor, 1.0);
}
