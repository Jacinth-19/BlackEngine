#define MAX_LIGHTS 16
struct PointLight { vec4 posRadius; vec4 color; vec4 spot; }; // spot: xyz direction light travels, w cos(outer); color.w cos(inner); w=-2 legacy point
layout(std140, set = 0, binding = 0) uniform Frame {
    mat4 viewProj; mat4 lightViewProj[3]; vec4 camPos; vec4 sunDir; vec4 sunColor; vec4 params; // params: ambient, shadowTexel, time, envMips
    PointLight lights[MAX_LIGHTS]; ivec4 counts; vec4 cascade; vec4 giMin, giInv; vec4 mood; mat4 mirVP; vec4 mirP; vec4 globals[32]; vec4 dbg; // dbg.x: editor Scene-view draw mode (0 shaded, 1 unlit, 2 albedo, 3 normals, 4 roughness, 5 metallic, 6 AO, 7 emission, 8 mipmaps) // mood: wetness, cloud, rain, unused // cascade: half width of the three shadow maps in metres. giInv.w: 1 when the light grid is ready // globals: named shader values (Lua globals.set / editor Shader Library)
} F;
struct Instance { mat4 model; vec4 tint; vec4 misc; vec4 morph; vec4 moff; }; // misc: jointOffset, blink, flash, lodFade | morph: weights[4] | moff: morphOffset(verts), morphStride(verts), -, -
layout(push_constant) uniform Material { vec4 base; vec4 emissive; vec4 mr; uvec4 mode; vec4 fx; } M; // mr: rough, metal, tile, alphaCut   mode: shading, flags, hasNormal, shadow map   fx: dissolve amount, dissolve edge glow strength
