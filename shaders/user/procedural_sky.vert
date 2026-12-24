#version 450

layout(push_constant) uniform PushConstants {
    mat4 invViewProj;
    vec3 sunDir;
    float time;
} pc;

layout(location = 0) out vec3 outRayDir;

void main() {
    vec2 uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    vec4 clipPos = vec4(uv * 2.0f - 1.0f, 1.0f, 1.0f);
    gl_Position = vec4(clipPos.xy, 1.0, 1.0);
    
    vec4 worldPos = pc.invViewProj * clipPos;
    outRayDir = normalize(worldPos.xyz / worldPos.w);
}
