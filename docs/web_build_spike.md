# Web build spike — feasibility, probes, and port plan (Dec 2026)

**Verdict: feasible.** The portable core (Lua scripting, math, scene/world logic,
cookers) compiles to WebAssembly today — proven by probes below. The real work
is one backend swap: the Vulkan GPU layer (`gpu.h` + `renderer.cpp` +
`cloth_neural.cpp`) reimplemented on Dawn's WebGPU C API, with SPIR-V shaders
translated to WGSL at build time. Everything else (platform, audio, assets) has
a known Emscripten path. No WebGPU code exists yet; this doc is the plan plus
measured evidence, not a claim of a working web player.

## Probe evidence (this sandbox, Emscripten 7.0.5 via emsdk)

1. **Lua**: all 32 `third_party/lua/src/*.c` files (the same set `CMakeLists.txt`
   builds, minus `lua.c`/`luac.c`) compile clean with `emcc -O2`, link into a
   test program, and run under Node: `WASM_LUA_OK 42`.
2. **Core math**: a TU including `src/core/math.h` compiles and runs:
   `MATH_OK dot=32.000000 cross=-3,6,-3`. The header-only core is wasm-clean.
3. **Renderer TU** (`src/runtime/renderer.cpp`), include-blockers in order:
   `vk_mem_alloc.h` (VMA, `third_party/vma` — supplied) → `imgui.h` (supplied
   next) → volk platform defines. I.e. the blocker is exactly the Vulkan
   backend surface, not the surrounding logic.

Reproduce: `git clone --depth 1 https://github.com/emscripten-core/emsdk`,
`./emsdk install latest && ./emsdk activate latest`, source `emsdk_env.sh`.

## Port surface (measured)

| Surface | Size | Web path |
|---|---|---|
| First-party engine (`src/**`, .cpp+.h) | ~8,972 lines | Compiles as C++20 → wasm (probes above) |
| Vulkan backend (`gpu.h`/`gpu.cpp`, `renderer.cpp`, `cloth_neural.cpp`) | 78 distinct `vk*` entry points; volk loader + VMA allocator | **Rewrite** behind the same `Gpu`/`Buffer`/`Image` facade on Dawn WebGPU C API (`webgpu.h`) |
| Shaders | 79 prebuilt SPIR-V in `content/` (+ `shaders/` GLSL sources, 23 build modules) | Build-time SPIR-V → WGSL (Tint from Dawn, or spirv-cross) |
| Cloth compute | Vulkan compute pipelines (`cloth_neural.cpp`, three-drape port) + `cloth_mesh.comp` | WGSL compute; note `_f16` shader variants — WebGPU fp16 is opt-in, f32 fallbacks already ship side by side |
| Platform/window | 29 distinct `glfw*` calls in 4 files (`main.cpp`, `editor.cpp`, `inputmap.h`, …) | emscripten-glfw (full GLFW API on canvas); main loop via `emscripten_set_main_loop` (RAF), matching the existing `--step` fixed-step model |
| Audio | miniaudio (vendored) | miniaudio has an Emscripten/WebAudio backend upstream — needs verification against the vendored version |
| UI | ImGui | `imgui_impl_wgpu` backend exists upstream |
| Physics | Jolt (`third_party/jolt`) | C++ → wasm compiles; exceptions/threading config needs care |
| Misc vendored | Lua ✓ (probed), Recast, stb, meshopt, cgltf, astcenc, json | Portable C/C++, expected clean |

## Backend strategy

- **Dawn (WebGPU C API) via Emscripten** is the C++ path: Dawn publishes
  Emscripten builds; `webgpu.h` is a C API our `gpu.h` facade can target
  directly (buffers/images/bind groups ≈ Vulkan descriptor sets, which makes
  the existing renderer structure — FrameU uniform, per-material sets,
  instancing — map over with least distortion).
- ANGLE is a dead end for this engine (it translates *down* to WebGL; we would
  still be writing to a GLES layer we don't have). Vulkan itself has no web
  target.
- **Sandbox gaps to expect**: WebGPU compute storage-atomics and workgroup
  limits vs the cloth solver's tuning; fp16 compute needs the `shader-f16`
  feature (keep the f32 variants as default on web); subgroup features in the
  mesh/cloth shaders may need fallbacks after SPIR-V→WGSL translation.
- **Threads**: ship single-threaded first (atomics-free sim). Wasm threads
  later require `SharedArrayBuffer` ⇒ COOP/COEP headers on the host page.
- **Assets**: `--preload-file` package first (project content ≈ 50 MB →
  `.data`), then fetch-streamed LOD textures. Saves move to IndexedDB
  (`-sIDBFS`) behind the existing save API.

## Phased plan (estimates after probes)

0. **Toolchain in CI** (days): pin emsdk; smoke-build Lua + core math to wasm
   and run under Node, like the probes here.
1. **Headless boot** (1–2 weeks): player links minus rendering (renderer
   stubbed), loads `levels/golden.blevel` from a preloaded package, runs
   `--sim`-style fixed-step updates in Node/wasm. Proves world/script/physics.
2. **WebGPU renderer** (3–6 weeks): Dawn backend for `gpu.h`; opaque +
   blend passes, sky, shadows (cascade atlas); ImGui wgpu shell; canvas
   resize/DPR. Golden-image compare vs llvmpipe desktop capture.
3. **Cloth on web** (2–4 weeks): SPIR-V→WGSL for cloth compute + mesh
   compute; verify against `shoetest` numbers (strain/tears/droplets).
4. **Player shell** (1 week): HTML shell, preload package, IndexedDB saves,
   touch controls mapping (inputmap already exists).
5. **Perf pass**: wasm threads behind COOP/COEP, texture streaming, FSR
   already in-tree.

## Risks / unknowns

- SPIR-V→WGSL feature gaps in our GLSL (dynamic indexing, `textureLod`
  biases, subgroup sizes) — discoverable early by batch-translating all 79
  shaders in phase 0/1 and counting failures.
- Safari WebGPU limits (bind group counts, buffer sizes) vs desktop tuning.
- Jolt wasm perf/exceptions; miniaudio Emscripten backend vs vendored version.
- 128 MB+ wasm memory growth for harbour-scale content; needs the same
  texture-eviction discipline as mobile.

## Gate in the build

`CMakeLists.txt` has a `BLACK_WEB` option that fails fast with a pointer to
this doc (with or without the Emscripten toolchain) until phase 1 lands — so
nobody discovers the gap by accident mid-configure.
