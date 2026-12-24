#version 450
layout(location = 0) in vec2 uv; layout(location = 1) in vec4 c; layout(location = 0) out vec4 o; layout(location = 1) out vec4 nd;
void main() { vec2 q = uv * 2.0 - 1.0; float r = uv.x < -0.5 ? 1.0 : clamp(1.0 - dot(q, q), 0.0, 1.0); o = vec4(c.rgb, 1.0) * c.a * r * r; nd = vec4(0); } // premultiplied; a=0 colour => additive
