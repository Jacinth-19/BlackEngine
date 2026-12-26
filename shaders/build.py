#!/usr/bin/env python3
"""Compile all shaders to content/shaders/*.spv. The files in user/ are compiled as delivered, with the small edits listed in PATCHES."""
import subprocess, sys, tempfile, shutil, re
from pathlib import Path
H = Path(__file__).resolve().parent; ROOT = H.parent; OUT = ROOT / "content/shaders"; OUT.mkdir(parents=True, exist_ok=True)
glslc = shutil.which("glslc") or next(iter(sorted((ROOT / ".cache/blackdroid/ndk/shader-tools").glob("*/glslc*"))), None)
if not glslc: sys.exit("glslc not found - run tools/blackdroid.py setup first (it brings one)")
_o = (H / "user" / "outline.frag").read_text(); AO_OLD = _o[_o.index("    if (linearDepth > 45.0) return 1.0;"):_o.index("    return clamp(1.0 - (normAO")]
AO_NEW = """    if (linearDepth > 60.0) return 1.0;
    vec3 P = reconstructWorldPos(uv, linearDepth); float a = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 0.7854, normAO = 0.0;
    vec2 reach = vec2(pc.texelSize.x / pc.texelSize.y, 1.0) * clamp(0.42 / linearDepth, pc.texelSize.y * 3.0, 0.14);
    for (int d = 0; d < 4; ++d) for (int step = 1; step <= 3; ++step) {
        float q = a + float(d) * 0.7854; vec2 o = vec2(cos(q), sin(q)) * reach * float(step) / 3.0;
        for (int k = 0; k < 2; ++k) { vec2 u = uv + (k == 0 ? o : -o); vec3 v = reconstructWorldPos(u, texture(normalDepthTex, u).w) - P; float l = length(v); normAO += clamp(dot(v, normal) / (l + 1e-4) - 0.12 - linearDepth * 0.004, 0.0, 1.0) * clamp(1.0 - l / 0.9, 0.0, 1.0); }
    }
    normAO *= 3.2 / 24.0 * (1.0 - smoothstep(35.0, 60.0, linearDepth));
"""
PATCHES = {
    # outRayDir was normalised per vertex; interpolating normalised corners of a full-screen triangle bends the sky.
    "procedural_sky.vert": [("normalize(worldPos.xyz / worldPos.w)", "worldPos.xyz / worldPos.w")],
    # the palette was tuned for a non-sRGB target; move it to linear light so it can light the PBR scene.
    "procedural_sky.frag": [("outColor = vec4(sky, 1.0);", "outColor = vec4(pow(max(sky, vec3(0.0)), vec3(1.9)), 1.0);")],
    # the glow of a 5x5 block of pixels becomes a wide one from bloom.frag, and exposure may now follow the scene.
    "postprocess.frag": [("layout(push_constant) uniform", "layout(binding = 1) uniform sampler2D bloomTex;\nlayout(push_constant) uniform"), ("for (int x = -2; x <= 2; ++x)", "bloomSum = texture(bloomTex, inUV).rgb; bloomWeight = 1.0;\n    for (int x = 3; x <= 2; ++x)"),
        ("clamp(pc.exposureScale, 0.90, 1.20)", "pc.exposureScale"), ("centeredUV * dist * (pc.ca + pc.glitch * 0.02)", "centeredUV * dist * (0.0022 + pc.ca + pc.glitch * 0.02)")],
    # 256 bytes of push constants exceed the 128-byte limit on many Mali/PowerVR devices: same block, now a uniform buffer.
    "outline.frag": [("layout(push_constant) uniform", "layout(std140, binding = 3) uniform"),
        # the occlusion compared depths only, so any sloped wall shaded itself and a ring showed at 45 m: measure against the surface plane, over half a metre.
        (AO_OLD, AO_NEW),
        # past the edge of the shadow map the fog went dark and drew a circle in the sky; dither the march so few steps do not band.
        ("float inLight = 0.0;", "float inLight = 1.0;"), ("rayDir * (float(i) * stepSize)", "rayDir * ((float(i) - fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))))) * stepSize)")],
}
MOBILE = [("int steps = 16;", "int steps = 6;"), ("step <= 3", "step <= 2"), ("float(step) / 3.0", "float(step) / 2.0"), ("int ssrSteps = 12;", "int ssrSteps = 6;"), ("float stepSize = 0.25;", "float stepSize = 0.5;")]
def comp(src, out, stage, defs=()):
    r = subprocess.run([str(glslc), "-O", "--target-env=vulkan1.1", f"-fshader-stage={stage}", *[f"-D{d}" for d in defs], "-I", str(H), str(src), "-o", str(OUT / out)], capture_output=True, text=True)
    if r.returncode: sys.exit(r.stderr)
for n, s in (("mesh.vert", "vert"), ("vat.vert", "vert"), ("mesh.frag", "frag"), ("shadow.frag", "frag"), ("fullscreen.vert", "vert"), ("env.frag", "frag"), ("fxaa.frag", "frag"), ("fsr_easu.frag", "frag"), ("fsr_rcas.frag", "frag"), ("taa.frag", "frag"), ("bloom.frag", "frag"), ("color.vert", "vert"), ("color.frag", "frag"), ("cloth_mesh.comp", "comp"), ("cloth_poke.comp", "comp"), ("hull.vert", "vert"), ("hull.frag", "frag"), ("ocean.vert", "vert"), ("ocean.frag", "frag"), ("sprite.vert", "vert"), ("sprite.frag", "frag"), ("ssao.frag", "frag"), ("ssao_blur.frag", "frag"), ("ssr.frag", "frag")): comp(H / n, n + ".spv", s)
comp(H / "mesh.vert", "shadow.vert.spv", "vert", ["SHADOW"])
comp(H / "vat.vert", "vat_shadow.vert.spv", "vert", ["SHADOW"])
with tempfile.TemporaryDirectory() as t:
    for f in sorted((H / "user").iterdir()):
        s = f.read_text()
        for a, b in PATCHES.get(f.name, []): assert a in s, (f.name, a); s = s.replace(a, b)
        p = Path(t) / f.name; p.write_text(s); comp(p, f.name + ".spv", f.suffix[1:])
        if f.name == "outline.frag":
            for a, b in MOBILE: assert a in s, a; s = s.replace(a, b)
            p.write_text(s); comp(p, "outline_mobile.frag.spv", "frag")
print("shaders:", len(list(OUT.glob("*.spv"))), "modules")
