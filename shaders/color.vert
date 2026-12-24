#version 450
layout(location = 0) in vec3 p; layout(location = 1) in vec2 uv; layout(location = 2) in vec4 c; layout(location = 0) out vec2 vUV; layout(location = 1) out vec4 vC; layout(push_constant) uniform P { mat4 vp; } P_;
void main() { gl_Position = P_.vp * vec4(p, 1.0); vUV = uv; vC = c; }
