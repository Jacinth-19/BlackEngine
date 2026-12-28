# Jasper Engine gap list — everything BlackEngine is missing (Dec 2026)

Diff of JasperEngine (`Arakuma-Studio/JasperEngine`: `docs/features.md` —
88 feature bullets, `README.md`, `docs/` guides, `editor/window/` — 290
files) against BlackEngine as of commit `1f28b55`.

**Legend:** ❌ missing · ◐ partial / different form · N/A by design (Jasper's
2D/pixel/HTML-UI surface; BlackEngine is a 3D engine)

**Totals:** ~55 missing · ~20 partial · 12 N/A groups. Editor-only items
already ported in the Dec 2026 tranche are listed at the end so this stays
current (the older table in `editor_redesign.md` still says "roadmap" for
those).

> Jasper marketing claims in its README (340+ MCP tools, signed nightlies,
> "six export targets") were treated as claims and cross-checked against its
> own docs where possible.

## 1. Editor windows & tools

- ◐ **Animation window** — dopesheet editing with key tangents, recording
  Scene/Inspector edits to keys, Reduce Keys dialog (timeline window +
  curve graph shipped — Batch N + animation curve UI `bbdd786`; we have an
  Animator *graph* editor, no clip editor). **Batch ER:** Timeline window
  gained a dopesheet (per-track key diamonds on a scrub ruler — drag to
  retime, double-click to insert an interpolated key, right-click a segment
  for its ease/tangent, delete row) and **Reduce Keys** (tolerance-based
  removal of redundant interior keys per track). Still no standalone clip
  editor: keys live on Timeline tracks / Animator graphs, clips are cooked.
- ◐ **Pose editor** — pose-to-pose humanoid authoring (drag hands/feet with IK,
  onion skin, feel presets); pose *runtime* exists, editor does not.
  **Batch ER:** Pose editor window targets the selected skeletal entity
  (joint tree, per-joint Euler XYZ drags from rest pose or current clip
  frame, live FK preview in Scene view), saves/loads
  `content/poses/*.pose.json` (dirty joints only); runtime `CAnimator`
  **Pose (json)** + **Pose weight** nlerp-blends the authored pose over the
  sampled clip pose by joint name. Missing vs Jasper: IK hand/foot dragging,
  onion skin, feel presets.
- ◐ **Avatar window / Humanoid Convert dialog** (cook-time retarget exists).
  **Batch ES:** Avatar window with a humanoid rig checklist (20 required
  bones + optional toes), source-skeleton picker, per-bone mapping table
  (auto by normalized name, manual override), save/load
  `content/retarget/*.bonemap.json`, and one-click Apply to the selected
  entity's Animator (sets Retarget clips from / Retarget bone map; runtime
  retargets). No .bmdl clip baking — retargeting stays runtime (see also
  Avatar Masks item below, still open).
- ◐ **Terrain editors** — sculpt brushes, foliage painter, terrain generate,
  quality/clipmap panels (terrain *runtime* exists). **Batch ET:** Terrain
  Tools window — sculpt brushes (pre-existing; brush-ring cursor added) and
  a foliage painter scattering model instances on the terrain (paint/erase
  strokes, density/radius/scale range/slope alignment, persisted as entities
  under a Foliage folder). Terrain generate = seed/resolution/height-scale
  in the inspector (pre-existing). Still open: clipmap LOD, quality/clipmap
  panels, true grass-blade rendering.
- ✅ **Voxel editor + runtime** — voxel volumes, slice view (`docs/voxels.md`).
  **Batch AK:** voxel runtime (§4). **Batch EU:** Voxel Editor window —
  slice-view grid painting (X/Y/Z axes, material swatches) + 3D surface
  painting with hover cell highlight.
- ✅ **Particle Effect designer** + module rows + Scene-view overlay —
  **Batch EV:** Particle/VFX Designer window edits a module stack
  (emitter/velocity/lifetime/size/gravity/color/burst, each enableable)
  over the `CVfx` component; presets (Sparks/Ember/Magic/Smoke); Save writes
  the fx graph JSON (flat mirrors + `modules`), Apply copies resolved values
  into the component; live scene-view preview burst + continuous preview.
- ✅ **Visual Effect Designer** (graph-based VFX authoring) — **Batch EV:**
  the fx graph gained a runtime-resolved `modules` array (`fxResolve`:
  enabled modules override flat/component params, mtime-cached reload so
  editor saves apply live); scene-view emitter overlay draws cone/spread,
  size ring and gravity direction in the effect color.
- ✅ **Texture Synthesis window/CLI** — extend/tileable/inpaint from examples
  with matching normal/roughness/height maps (CLI texture generation exists)
  **Batch EX:** Tools → Texture synthesis window picks any PNG/JPG under
  content/, previews source+result, applies Make-tileable (wrapped crossfade;
  probe seam 63.3→16.4), Extend 2x (bilinear; probe 256²→512²), or Inpaint
  transparent (BFS-dilation grow + diffusion smoothing; probe hole filled
  (236,176,172) with a smooth boundary row), then Save texture set writes
  `<name>.png` + `_height/_normal/_roughness.png` under textures/.
- ✅ **Noise Graph editor window** (noise textures exist in runtime/tools) —
  **Batch EX:** Tools → Noise graph stacks Value/FBM/Ridge/Billow nodes
  (Replace/Add/Multiply/Blend-50, scale/gain/lacunarity/octaves/remap/invert/
  tileable-wrap/seed); Generate evaluates a tileable heightfield (probe seam
  0.39), Send to synthesis feeds it into the synthesis window, Save height
  set writes the same 4-map set.
- ✅ **Skinning weight painter** (skinning runtime exists) — **Batch EW:**
  models retain CPU vertices; strokes paint one bone's influence (add/erase/
  set-full, radius falloff, renormalized) in bind pose with a heat overlay
  (blue→red) and brush ring, persisting to `<model>.weights.json` sidecars
  (base64 j/w per vertex) that the runtime applies at load.
- ❌ **Title Designer** — metal/bevel/glow/lens-flare title art baked to textures
- ❌ **Built-in version control** — Git + Subversion panels
  (`docs/editor/version-control.md`, `docs/mcp/guide/vcs.md`)
- ✅ **Scene-view Draw Modes** (Unlit/Albedo/Normals/Roughness/Metallic/AO/
  Emission/Mipmaps material inspection; mesh pass only, Scene tab only) (Batch EQ)
- ❌ **Frame Debugger** (named draws per frame)
- ◐ **Profiler window** — we have Tracy zones + Statistics rows; Jasper's full
  Profiler (GC Alloc per scope/callback, per-object draw attribution) missing
- ❌ **Jobs/Memory window** (jobs + memory dashboard)
- ❌ **Audio Captures window** and **Sound Browser** (CC0 library browser)
- ❌ **Edit-time physics placement** — press G, tools slide/stop against
  geometry, Space drops objects ("place-physics" CLI too)
- ❌ **Game-view extras** — resolutions panel, input replay bar, Play-mode
  changes panel
- ❌ **Input recording/replay window** with divergence checks (recorder exists
  in CI/golden form only)
- ❌ **Inspector Referenced-By / Notes rows** (asset Find-References exists via
  Assets cards; per-field referenced-by and notes missing)
- ❌ **Palette asset fields + Apply Palette dialog** (command palette exists)
- ❌ **Image viewer window**, **Bitmap font inspector**, **Height import
  fields**
- ❌ **Loading window**, **Build Report window**
- ✅ **Project Hub** — Window > Project Hub: recents (~/.blackeditor.json),
  folder discovery scan, new-project scaffold (black.project.json +
  starter level; templates ❌) (Batch EP)
  Started tour is a partial equivalent)
- ✅ **Rebindable shortcuts** — Window > Shortcuts rebinds 25 actions
  (press-keys capture, conflict detection, per-action reset/clear),
  persisted to saved/settings.json (Batch EO; YAML catalog ❌)
  is fixed)
- ❌ **Editor file-picker window** as a dedicated modal (Assets panel covers
  most of it)
- ❌ **Animation Statistics window**, **GameStats window**
- ❌ **Fluid simulation inspector tuning + dye-painting brush** (GPU fluid sim
  itself also missing — see §8)

## 2. Animation

- ✅ **Vertex Animation (VAT)** — runtime bake of a clip into texture
  crowds: CVatCrowd skins the clip once on CPU (same FK path as the
  animator), caches `<model>.vat<clip>_<fps>.bin` beside the model,
  renders instanced via vat.vert with per-instance phase/speed
  (Batch AJ). Baker window / `bake-vat` CLI ❌ (runtime bake instead)
- ✅ **GPU crowd instancing** — VAT Crowd component: count/seeded
  disc placement, yaw/scale/tint jitter, shadow casting (Batch AJ)
- ❌ **Lattice deformers** (FFD cages: bend/squash/twist/wobble in Scene view)
- ❌ **Avatar Masks** (`.mask` files: humanoid body-part + bone-path masks on
  Animator layers; layers/weights exist, masks don't)
- ❌ **Mesh Space Rotation** layer flag; **Random Variations** on Animator states
- ❌ **Binary FBX import** (glTF/OBJ via cook exist; FBX→glTF conversion via
  ufbx missing — known backlog item)
- ◐ **Spring Bones** — we have a `C_SPRINGS` component (secondary motion), not
  Unity-style spring-bone chains with collision spheres
- ◐ **Morph targets** — model pipeline support is partial vs Jasper's
  editor-visible morph workflow
- ◐ **Tweens with easing / crossfade blending / keyframe tracks** — runtime
  animation exists; a tween/track authoring layer doesn't
- (Present: Animator state graph editor, cook-time humanoid retargeting,
  pose runtime, cloth/hair skin simulation — the last three are BlackEngine
  strengths Jasper doesn't list.)

## 3. Rendering, materials & post

- ✅ **SSAO** — dedicated half-res slice-gather pass + bilateral blur,
  composited in postprocess, strength = Sky > Ambient occlusion
  (Batch AE; supersedes the outline-pass GTAO). Baked AO vertex/texture
  variants ❌
- ✅ **Volumetric fog and volumetric clouds** — raymarched fog with
  shadow marching, HG phase, height falloff and front-to-back
  extinction (Batch AG); fbm cloud layer in the sky shader driven
  by Sky > Cloud cover (wired in AG; default 0 = legacy look)
  smoke is a known backlog item)
- ✅ **SSR (screen-space reflections)** — dedicated half-res pass:
  view-space reflected-ray march vs ND + bisection refinement,
  fresnel-weighted, Sky > Reflections strength (Batch AF). Ray-traced
  reflections (`rtrace`) also exist
- ◐ **Baked indirect light + auto-placed/pruned light probes** — our baked GI
  is a voxel grid; Jasper-style probe placement/pruning UI missing
- ❌ **Animated static-light effects** (14 effects: candle, fire, strobe,
  fluorescent…) for baked lights
- ✅ **Stochastic tiling** on Lit materials — Mesh > Stochastic
  tiling: per-cell hashed rotation/offset 4-corner blend over
  albedo/normal/ORM (Batch AH). Hex-grid variant ❌, terrain-shared
  via mesh UVs
- ✅ **Global shader values** — `F.globals[32]` named UBO slots + Lua
  `globals`/`shader.setGlobal`, Mesh Global slot emissive (Batch AA)
- ✅ **Async shader compilation** — multi-threaded pipeline builds
  with per-thread caches merged into the shared cache, shader-module
  cache, persistent on-disk pipeline cache (Batch AI)
- ◐ **Post-processing Volumes** — we have Sky-entity post params + presets,
  not blended Unity-style volumes with priorities
- ◐ **40+ ready-made shader library** — we ship ~25 shader modules + the
  shader graph editor; no curated toon/matcap/glass/etc. library catalogue
- ◐ **LOD cross-fade** (`docs/lod.md`) — LOD exists in cook/renderer; Jasper's
  cross-fade presentation missing
- ❌ **Shadow budgets panel** (`docs/rendering/shadow-budgets.md`)
- ❌ **Custom post-process authoring with live viewport recompilation** in the
  editor (shader graph covers materials; post-pass authoring is code-only)

## 4. World building

- ◐ **Terrain sculpting/clipmap LOD/grass+tree painting** (runtime terrain +
  height import exist). Sculpt brushes + foliage (tree/prop) painting shipped
  (Batch ET, see §1); clipmap LOD and grass-blade rendering still missing.
- ✅ **Voxel volumes** (caves/digging) — **Batch AK:** `CVoxel` component
  (material-per-cell grid, seeded fbm surface + 3D-noise caves, base64
  persistence), face-culled meshing into the terrain-style GenMesh path
  (render/collision/raycast/GI all work), Lua `voxel.get/set/dig/count/size/fill`
  with body rebuild on edit. **Batch EU:** slice-view + 3D painting editor.
- ◐ **Navigation crowds** — navmesh + NPC steering exist; Jasper's crowd
  simulation + grid A* presentation missing
- (Present: splines for roads/walls/rivers, PCG buildings/layouts — ours go
  beyond Jasper's docs here.)

## 5. Physics

- ❌ **Edit-time physics placement** (see §1)
- ◐ **Ragdolls** — character physics exists; a ragdoll authoring/setup workflow
  is missing
- ◐ **2D physics** — Box2D bodies shipped (Batch W); 2D *joint set* N/A,
  3D Jolt joint coverage is partial
  vs Unity's full Rigidbody field set (per-body interpolation, centre of mass
  editing in the Inspector)
- (Present: Jolt 3D rigidbodies/colliders/joints, `C_VOLUME` gameplay volumes,
  cloth/mesh collision.)

## 6. Audio & video

- ❌ **Audio Mixer snapshots** and mixer **effects** routing (mixer window
  itself ported Dec 2026; snapshots/effects not)
- ❌ **Ambience-without-scripts** system
- ❌ **Built-in CC0 sound library** + Sound Browser
- ◐ **Video Player parity** — video component exists; Jasper's per-platform
  AV1/WebM + MP4-through-platform matrix does not (Vulkan-only here)

## 7. Scripting & runtime services

- ✅ **DontDestroyOnLoad / persistSingleton** — persistent entities +
  subtrees survive scene loads with id remapping (Batch AB);
  move-to-scene via `loadAdd` streaming
- ✅ **HTTP(S) client** — libcurl dlopen'd at runtime (no link dep),
  timeouts + size cap + redirects; Lua `http.get/request/async/poll/
  texture` (Batch AD). Per-platform stacks/resume still ❌
  textures-from-URL, offline simulation) — `net.cpp` exists but is hardening-
  pending and desktop-only
- ❌ **Native bridge** — Lua→Java/Kotlin/Swift/ObjC/JS + C++ plugins with
  project settings for Gradle/pods/SPM etc.
- ❌ **Console variables** (typed `DebugOverlay.addVariable` runtime vars)
- ❌ **Remote console** for dev builds (device strip, `eval_lua` into a
  running game on device/emulator/browser)
- ❌ **On-device debug overlay** (IngameDebugConsole + Graphy-style stats/FPS
  panel in Play and exported games)
- ❌ **Lua breakpoints/logpoints** in the code editor (we have a visual-script
  debugger, `vsdbg`; Lua gutter breakpoints with conditions/hit counts missing)
- ❌ **Debug draw shapes** (`Debug.drawLine/Ray/WireBox/WireSphere/Text`),
  **Event-dispatch log** ("Event Lines")
- ❌ **Check Build Content in Play** (warns when Play loads a file a stripped
  build would omit)
- ◐ **MonoBehaviour lifecycle parity** — Jasper: `init/onEnable/start/
  onDisable/onDestroy` + app pause/focus/quit, `GameObject.find*` scene-wide;
  ours is a leaner Lua lifecycle
- ◐ **Coroutine wait\* family** (`waitRealtime`, `waitUntil`, `waitFor`,
  `waitForFixedUpdate`…) and Unity `Time` names — Lua coroutines exist,
  the Unity-style wrappers don't
- ◐ **PlayerPrefs** API parity (saves v2 exist; Unity-name prefs layer missing)

## 8. In-game UI

- ❌ **GPU fluid-simulation component** (Dobryakov port) with Inspector presets
  and edit-mode preview — listed here because Jasper ships it as a component
- ❌ **Runtime UI toolkit** — Rect Transforms, layout groups, widgets
  (buttons/inputs/scrollbars), Canvas Groups, Canvas Scaler, text
  outlines/shadows (our in-game UI is code-drawn ImGui menus; no component UI)
- ✅ **Off-screen indicators** — `CIndicator` edge arrows + labels (Batch AC)
- ◐ **Multi-touch UI** — touch controls exist in the player; a UI-layer
  multi-touch system doesn't
- ❌ **Thick lines and trails** component (`docs/mcp/guide/lines-trails.md`)

## 9. Platforms, backends & export/shipping

- ❌ **iOS export** (Android exists, built without Gradle)
- ❌ **Web export** — real build (ours: platform probe only; Dawn/WebGPU port
  is backlog)
- ❌ **Metal and Direct3D 11 backends**; **OpenGL/GLES editor backend**
  (BlackEngine is Vulkan-only; Jasper: 5 backends via sokol-gfx)
- ❌ **Content bundles** — signed, compressed `.jbundle` scene bundles that an
  installed game downloads and mounts (nearest: prebuilt-player packaging)
- ❌ **Content protection** — encrypted content, Lua bytecode shipping, APK
  anti-repackaging
- ❌ **Prebuilt-player parity details**: per-user `data://` locations on
  desktop Compile builds, signed/notarized macOS pipeline, AppImage builds
- ❌ **Update checker** (nightly-available banner; "nothing else is sent")
- ❌ **Safe areas + device simulation** (notch/Dynamic Island/punch-hole
  overlays in Game view) — Device Profiles ported, safe-area system not
- ◐ **Platform services** (achievements, cloud saves…) — Steam backend exists
  as a stub pending the live backend

## 10. Tooling, AI agents & CLI

- ◐ **MCP server scale** — ours: 9 tools. Jasper: **340+ tools**, editor-as-
  MCP-server ("an agent builds scenes, writes scripts, plays the game and
  takes screenshots in the real editor")
- ❌ **`jasperengine-editor call` CLI** (every MCP tool from a shell)
- ❌ **Headless benchmark with replay compare** (`benchmark --input/--compare`)
  — CI validate/golden captures are a partial equivalent
- ❌ **`place-physics` CLI**, **`bake-vat` CLI**, **`synthesize-texture` CLI**,
  **`generate-sprite-normals` CLI**, **`check --normals`**
- ❌ **Shader compiler cross-translation** (HLSL/Metal targets; ours compiles
  GLSL→SPIR-V only)
- ❌ **In-editor game tests** (`Tests/` folder + Test Runner with frame-time
  budgets over replays) — external `tools/ci.sh` covers build/sim/golden but
  is not an editor feature
- ❌ **WebGL2/mobile-first feature budgeting** as an engine-wide constraint
  (Jasper: "a feature that is off costs nothing"; ours targets desktop iGPU)

## 11. Already at parity or ahead (for honesty)

PBR + cascaded-style shadow maps, sky IBL, fog, planar mirrors, baked GI
(grid), Jolt physics, terrain runtime, navmesh, splines, PCG buildings,
decals, ocean shader, video component, saves v2, localization + loccheck,
input-actions editor, dialogue graph, shader graph, Animator graph editor,
humanoid retargeting at cook time, prebuilt-player packaging, Android build
without Gradle/Studio, Docker-per-target CI, Tracy instrumentation —
plus BlackEngine-only systems Jasper doesn't list: cloth solver, hair,
skin/decal detail, face graph, weather states, MCP server (small).

## 12. N/A by design (Jasper 2D / pixel / HTML-UI surface)

Implemented so far (Batches S–V): sprites + 2D sorting/batching,
sprite atlases + sheet animation + editor preview thumbnails, Aseprite import
(JSON export and binary `.aseprite`), sprite normal-map generation
(Sobel height→normal + `check --normals` validation), tilemaps
(rect/iso/hex/staggered rendering, cardinal-16 + blob-47 autotiling,
Tile Rules, Tiled JSON import, editor grid painter), Box2D 2D physics
(`CBody2D` component + Lua `phys2d` queries).

Still planned (Batches W–Z): 2D lights/normal maps/shadow casters, pixel-perfect camera,
pixel-art suite (cleanup, pixel FX, pixel fonts, palettes),
HTML/CSS UI (flex/grid, `env(safe-area-inset-*)`).

## 13. Ported in the Dec 2026 tranche (no longer missing)

Scene/Game tabs de-overlapped · Hierarchy F2 rename + Ctrl+C/X/V · Assets
folder history + Create menu (Folder/Lua/Level/JSON/Text) + Find References ·
Scene Check · Mesh Audit · Audio Mixer (sliders/mute) · Saved Data ·
Localization Tables · Test Runner · Device Profiles · Crash Reports ·
Post Presets · Systems window · code-editor external-change bar · Statistics
jobs/threads rows · Assets scroll-wheel item sizing.

## 14. Partials closed (Batches A–V, Dec 2026)

Every ◐ above was closed in the "fix all partials" sequence; full CI
re-run after Batch R: 13/13 PASS. Re-run after Batch U: 13/13 PASS. Re-run after Batch V: 13/13 PASS. Re-run after animation curve UI: 13/13 PASS. Re-run after Batch W: 13/13 PASS. Re-run after AA+AB+AC: 13/13 PASS. Re-run after AD: 13/13 PASS. Re-run after AE: 13/13 PASS (golden re-recorded). Re-run after AF: 13/13 PASS (golden re-recorded). Re-run after AG: 13/13 PASS. Re-run after AH: 13/13 PASS. Re-run after AI: 13/13 PASS. Re-run after AJ: 13/13 PASS. Re-run after EO: 13/13 PASS. Re-run after EP: 13/13 PASS. Re-run after EQ: 13/13 PASS.

- **A** (`33e6891`) — MonoBehaviour lifecycle parity, coroutine `wait*`
  family, PlayerPrefs layer, tweens/easing, Time + Timer + Invoke.
- **B** (`540e340`) — rigidbody centre-of-mass editing + interpolation.
- **C** (`a997eba`) — Post-processing Volumes (priority-blended).
- **D** (`2bacc77`) — Profiler window (Tracy graph, zones %, Lua GC).
- **E** (`32c11ad`) — Navigation crowds/agent params (Nav Agent).
- **F** (`b0298a9`) — Spring Bones collision spheres.
- **G** (`399914e`) — LOD cross-fade.
- **H** (`9c8b79d`) — Audio Mixer snapshots + effects routing (was ❌).
- **I** (`ff4a2f2`) — Ragdoll authoring/setup workflow.
- **J** (`992ca20`) — Multi-touch UI input (`input.touches()`).
- **K** (`abdd2c9`) — Morph targets (named glTF targets, BMDL v2).
- **L** (`f2e9e9f`) — Shader Library (8 models + 16 presets + modules).
- **M** (`e3284d4`) — Baked GI persistence + auto-placed light probes.
- **N** (`e4fb493`) — Keyframe tracks (Timeline component + window).
- **O** (`1c848b0`) — Full 3D joint set (Fixed/Hinge/Slider/Distance/
  Spring/SixDOF, motor + break force, world-anchor mode).
- **P** (`52bf7c1`) — Video Player parity (cook-time ffmpeg → portable
  .bvid, speed/start-time/audio, Lua `video` module).
- **Q** (`bc9369f`) — Platform services (string achievements + progress,
  cloud list/delete/quota, stats, local leaderboards).
- **R** (`4fae7db`) — MCP server scale (32 tools: file-based .blevel
  scene editing, project/assets/script/code tools, cook/validate/
  bake/build/git; `--list-tools`/`--call` CLI parity).
- **S** (`b8d9270`) — 2D sprites (§12): `CSprite` component, dedicated
  sprite pipeline with merged per-frame buffer, layer/order/depth sorting
  + texture-run batching, Lua `sprite` module, editor Inspector section.
- **T** (`bcddfa3`) — Sprite atlases + sheet animation (§12):
  `blackcook atlas` shelf packer → `.btex` + `.bspr` manifest with
  auto-clips, `CSpriteAnimator` (Loop/Once/PingPong), Lua `spriteanim`
  module, MCP `cook_atlas`; also fixed sprite fog (aux depth write).
- **U** (`bf7af3a`) — Aseprite import + sprite normals (§12): `blackcook aseprite`
  (JSON export with trimmed-frame compositing + frameTags, and binary
  `.aseprite` — layers/groups, raw/compressed/linked cels, palettes,
  tags; zlib linked when available), Sobel height→normal sprite maps
  (`texture … sprnrm`, aseprite `--normals` → `<name>_n.btex`),
  `blackcook check --normals` validation, editor `.bspr` thumbnails
  (Assets type registered), MCP `cook_aseprite` + `check_normals` (35 tools).
- **V** (`cf21ff8`) — Tilemaps (§12): `CTilemap` component (orthogonal/
  isometric/hex pointy+flat/staggered, Tiled flip bits incl. diagonal
  transpose), `blackcook tileset` (`.btset`) + `blackcook tilemap`
  (Tiled JSON → `.btile`), cardinal-16/blob-47 autotiling + Tile Rules
  (cook-time and runtime Lua), solid queries via tileset solid list,
  editor Inspector tile-grid painter, Lua `tilemap` module, MCP
  `cook_tileset`/`cook_tilemap` (37 tools).
- **Animation curve UI** (`bbdd786`) — curve graph pane in the Timeline
  window: draggable keys, double-click to add, alt-click to delete,
  X/Y/Z channel radios, playhead line; per-key segment ease (shared
  `timelineEase` incl. new `Step`/`Smooth`) stored as optional 3rd key
  element, runtime evaluates destination-key ease.
- **W** (`509a384`) — Box2D 2D physics (§12): vendored Box2D v2.4.1,
  `CBody2D` "Rigid Body 2D" component (static/dynamic/kinematic, box or
  circle, sensor/bullet/fixed-rotation, gravity scale, damping), 120 Hz
  substepped world separate from Jolt, entity sync both ways, live
  contact pairs, Lua `phys2d` module (velocity/impulse/force/wake/mass/
  touching/ray/overlap/gravity).
- **AA+AB** (`811d9c1`) — global shader values (`F.globals[32]` named
  registry in the Frame UBO, Lua `globals.set/get/list` +
  `shader.setGlobal`, Mesh Global slot/amount emissive, Shader Library
  Global Values editor) and DontDestroyOnLoad persistence (entity
  `persist` flag, stash/restore across `load()` with subtree + id
  remap, singleton registry, Lua `game.dontDestroyOnLoad/singleton/
  registerSingleton/loadLevel`).
- **AC** (`7bd80df`) — off-screen indicators: `CIndicator` component (target,
  label, color, margin, distance readout), edge-clamped arrow + label
  HUD commands from `World::indicatorUpdate`, Lua `indicator` module.
- **AD** (`9d51fb4`) — hardened HTTP client: runtime-dlopen libcurl,
  sync/async Lua `http` module (thread-pool, script-thread callback
  drain, per-entity cancel), `http.texture` remote-image registration.
- **AE** (`52495bd`) — dedicated SSAO: half-res slice gather from the
  ND target + depth-aware bilateral blur, composited in postprocess;
  Sky > Ambient occlusion drives strength (outline GTAO disabled).
- **AF** (`6a37094`) — dedicated SSR: half-res view-space ray march
  (growing steps + bisection) vs ND, fresnel-weighted additive
  composite in postprocess (binding 3, dedicated postL layout);
  Sky > Reflections strength (outline SSR disabled).
- **AG** (`39f2cae`) — volumetric fog upgraded in the outline pass to
  front-to-back compositing (transmittance/optical depth, scene
  attenuated + inscatter); CSky "Cloud cover" wired to env.cloud
  (previously dead) enabling the sky-shader fbm cloud layer.
- **AH** — stochastic tiling: `MF_STOCHASTIC` material flag + CMesh
  toggle; mesh.frag samples albedo/normal/ORM through a per-cell
  hashed rotation/offset 4-tap blend when enabled.
- **AI** (`4a912b1`) — async shader/pipeline compilation:
  `Gpu::pipelineAsync` builds pipelines on worker threads with
  per-thread VkPipelineCaches merged into the shared cache; shader
  modules cached by name; persistent on-disk pipeline cache in
  `~/.cache/blackengine/` (BLACK_PIPE_SYNC / BLACK_PIPE_CACHE env
  kill-switches).
- **AJ** (`a715dd0`) — VAT crowds: `CVatCrowd` + runtime clip bake
  (RGBA32F positions + octahedral normal/tangent, disk-cached),
  `vat.vert` instanced fetch pipeline with shadows, LOD0-pinned.
- **EO** (`68292a7`) — rebindable editor shortcuts: 25 actions,
  chord capture with conflict detection in Window > Shortcuts,
  persisted in `saved/settings.json` (`keys`), live menu labels.
- **EP** (`e60c9aa`) — Project Hub (Window > Project Hub, `hub.cpp`):
  recents in `~/.blackeditor.json`, folder discovery scan, new-project
  scaffold (black.project.json + starter level); opening a project
  spawns a fresh editor process on its start scene.
- **EQ** — Scene-view draw modes (Unlit/Albedo/Normals/Roughness/
  Metallic/AO/Emission/Mipmaps) via `F.dbg` frame uniform + mesh.frag
  branch, editor Scene tab only, combo in viewport view popup.
- **EY** — Import Settings window (Tools > Import settings): browse cooked
  .btex/.bmdl assets, per-asset `<asset>.import.json` sidecars (texture
  source/kind/max/strength; model source/anim/tris/texmax/scale/skip
  nodes/only node/per-clip toggles), Reimport via blackcook (new
  `--clips` filter), project defaults in saved/import_defaults.json
  seeding the Import dialog (906e178).
- **EZ** — Prefab instance editing: `CPrefab` "Prefab Link" component
  (editor-only link; instance subtree baked into the level, player
  unchanged), prefabs as level-format JSON under prefabs/, Create Prefab
  (hierarchy menu/palette), Inspector instance banner with live override
  diff (normalized vs component defaults + enum names) and Apply /
  Revert / Unpack, prefab stage editing (scene stash/restore), Assets
  double-click + viewport drag instantiate (d5d8f15).
- **FA** — FabricPlay-equivalent interactive cloth damage (original
  clean-room implementation): `CFabric` "Fabric" component (11 fabrics,
  9 liquids, Fine mesh Low/High, 12 skeleton garments + fit-to-object,
  damage state base64 in the level file). Editor FabricPlay window
  (Tools menu): hold-LMB Pull/Rub/Liquid/Fire painting in the viewport
  (keys 1-4, Ctrl+LMB water, Z undo tear, R repair, Esc finish, Space
  record play/pause), per-fabric tear character (nylon ladders, denim
  white-thread fray, latex stretch-snap, knit row unravel, film slits,
  puffer splits, leather peel...), soak diffusion/drying, Make worn,
  Wash off, stroke recording + replay, and Bake damage into the base
  texture (+normal/roughness) for cooked builds ("use your own
  material", the chosen fabric preset defines the behaviour). Runtime
  replays baked damage from vertex colours on a generated mesh (no
  cloth simulation, matching the reference addon's model). Verified by
  editor probes (garment/model fit, tear/ladder/rub/fire/soak, codec
  round-trip, pull-to-tear, record/replay determinism), a player smoke
  test, and full CI 13/13. Known limits: fit-to-object on animated
  characters is a bind-pose shell (garments follow the skeleton);
  liquid-on-skin degrades to garment soak-through (ba36673).
- **FB** — Multi-scene editing: additive .blevel scenes composed into one
  editor World (Scenes window — View menu / BLACK_EDITOR_PAGE=scenes):
  add/close scenes, active-scene flag, Hierarchy scene headers (click to
  activate), per-scene dirty tracking, Save per scene + Save all
  (Ctrl+S saves the active scene), autosave per dirty scene. Entities
  keep live ids in the shared World with a per-scene live->file id map,
  so saves write each scene's own file with its original ids (no churn,
  collisions remapped in memory only); new entities join the active (or
  their parent's) scene. The scene table rides inside undo/play-pause
  snapshots as a top-level "editorScenes" key (ignored by the runtime),
  so undo and stop-play restore the full composition; quit/open prompts
  save all dirty scenes. Play-in-editor runs every open scene; the
  standalone player still loads a single level (runtime additive
  loading deferred). Prefab stage collapses to the prefab scene and
  restores the composition on Done. Verified by editor probes
  (add + save-back id/position fidelity, undo/redo across scene add,
  close), the EZ prefab self-test as regression, and full CI 13/13
  (54b4a69).
- **FC** — Editor Frame Debugger: one-frame draw capture in the renderer
  (armed capture records every issued draw in GPU order — shadow
  cascades, main instanced batches, oceans, sprites, fullscreen/post,
  mirror hulls — with pass, submesh/LOD, index/instance counts and the
  submitting entity). Tools > Frame debugger window lists the captured
  frame (pass filter + entity/pass text filter, clipper-backed),
  click-to-select the entity, and shows mesh/material-push/entity
  details; summary line reports draws/tris/instances/VRAM. Zero cost
  when not armed (single branch per draw); player unaffected. Verified
  by probe capture on glasshouse (315 draws, 161 shadow / 94 main, 255
  entity-attributed, first main draw = Body) + screenshot + CI 13/13
  (1fbb2c1).
- **FD** — Editor Jobs & Memory + Sound Browser: worker-thread pools
  (main, Jolt physics pool, GPU pipeline-compile workers, GI bake
  workers + busy flag), last-frame job times (physics/script/anim/
  render CPU/cloth), and memory (VRAM used/budget, texture cache
  bytes/count/evictions/budget, decoded-sound cache, entities, physics
  bodies/active, particles/shards). Sound Browser adds master-output
  capture via a tap node between limiter and endpoint (record up to
  90 s, save as audio/captureN.wav), merges disk .wav files with the
  decoded cache, and previews sounds in place. Verified by probes
  (JOBSPROBE hw/pipe/tex live counts; SOUNDPROBE saved a 33 s WAV on
  the null backend) + screenshots + CI 13/13 (6d488cf).
- **FE** — Edit-time physics placement: View > Edit-time physics (or
  the viewport atom toggle) creates the physics system in edit mode,
  snapshots authored poses, and steps bodies every frame; gizmo drags
  (and large inspector edits) teleport the dragged subtree's bodies to
  the new pose with velocities zeroed, kinematic bodies follow as
  usual. Exit restores authored poses (non-destructive); View > Bake
  transforms keeps the simulated poses (undoable). Play/open-level
  auto-exits. Verified by probe (cube fell exactly 3.000 m onto a
  slab, refell after an entity teleport, authored poses restored) +
  screenshot (372 bodies, 3 active) + CI 13/13 (77bee4e).
- **FF** — Input recording/replay: a per-frame hook after the platform
  poll records {dt, move, look, down, touches} to JSON (content-
  relative, e.g. input/rec1.json); replay overwrites device input with
  pressed edges recomputed and touches restored, optional loop. Editor
  face is the Input Recorder window (Tools); blackplayer --ffplay
  <path> replays from the CLI. Verified by probe (record/save/load/
  replay round-trip incl. a touch sample) + player --ffplay smoke
  (40 frames, exit 0) + CI 13/13 (fa4aff1).
- **FG** — SpringFX spring bones (SpringFX/Superhive parity): CSprings
  gains renamable groups serialized as JSON (fxGroups) with per-group
  stiffness/damping/gravity/wind+turbulence/radius/falloff/blend and
  Hair/Breast/Tail/Soft/Stiff presets; hierarchy chains below each root
  (pinned root, branching, longest-path continuation), angular limits,
  location+rotation springs, segment-vs-sphere/capsule/plane colliders,
  and self-collision strand separation. Editor face is the SpringFX
  window (Tools): group list/edit, add-root by joint name, collider
  editing, hair-card auto chains from skin weights on hair/card
  submeshes, bake-to-keyframes (component-stored fxBaked, deterministic
  playback, 0.5s pre-roll settle) and VRChat PhysBones JSON export.
  Legacy CSprings fields remain a single-group fallback. Verified by
  probe (72 baked frames x 15 bones from a wind-excited bump) +
  screenshot + CI 13/13 (d801f1e).

- **FH** — mega-batch closing the remaining gap list: runtime adds
  CAmbience (positional looping beds via audioPlayAt/SetPos/Stop),
  CLattice (FFD bend/twist/squash/pinch over a source bmdl into
  CMesh.gen), CCrowd (seek + separation steering), Entity.notes,
  animated CLight FX (candle/fire/strobe/pulse/lightning), CAnimator
  avatar masks (body-part JSON weights blended toward rest pose),
  springs type-3 mesh colliders (dominant-bone triangles, animated
  with the bone) and clip-excited springs baking, debug draw
  (dbgSphere/line/box/ray → renderer lines + ImGui text overlay,
  dev.debugDraw gated), typed cvars (settings/cvars.json, remote
  console 127.0.0.1:7777 gated by dev.remoteConsole, game.timeScale)
  and Lua native/ui/debug/cvar/breakpoint libraries. Editor adds
  Title Designer (atlas-rendered PNG), VCS panel, Image Viewer,
  Bitmap Font Inspector, Height Import, Loading-screen designer,
  Build Report, Animation Statistics, Game Stats (transport +
  timeScale), Shadow Budgets, basic Dopesheet (scrub/pose preview/
  key export), Lattice/Mask/Morphs/Ragdoll authoring, Post
  Authoring, Fluid/Dye VFX panel, Crowd spawner, Cvars table,
  file-picker modal, inspector notes + Referenced By, and a
  missing-asset check on Play. ufbx is vendored
  (third_party/ufbx) for a binary-FBX pass; the ASCII FBX cook
  path is unchanged. Verified by fhprobe (lattice/mask/cvar/dbg/
  crowd/bake all pass, clip-excited bake 36 frames x 15 bones) +
  CI 13/13.

Still ❌ by design or deferred: the ❌ entries above (dopesheet
tangent editing, terrain sculpting + foliage painting, skinning-
weight painting, multi-scene editing) — start only on request.

Batch FI (2026-12-27): binary-FBX cook via vendored ufbx is now
live (static meshes verified visually — box + spider; joint/clip
export coded but untested, no skinned sample available in-repo).
Runtime additions: CTrail ribbon component (socket-aware,
subdivided at low fps), CLight2D sprite lights (CPU-tinted into
sprite/tilemap vertex colours), pixel-perfect camera snap
(CCamera), hex-stochastic tiling (MF_HEXSTOCH + pointy-top hex
sampler in mesh.frag), terrain grass blades baked into the
terrain mesh (seeded scatter, slope-checked, excluded from the
GI/nav soup), CAnimator mesh-space rotation + random variation,
crowd agent→target debug lines (dev.debugDraw), adjustable GI
probe spacing (editor Lighting window slider), World event log
(game.events() in Lua), game.safeArea() (dev.safeArea cvar),
data:// per-user paths, and mountable signed-by-CRC .jbundle
content bundles (JBND v1, optional FNV-1a XOR scramble, readFile
consults mounted bundles first). CLIs: blackplayer/blackeditor
--bake-vat <model> <clip> <fps> (verified: dancer clip baked
385 frames x 8056 verts). Editor: GI spacing slider.
CI 13/13 PASS; grass/trail/2D-light/hex-stochastic verified by
headless player captures of a throwaway test level (removed).

Still ❌ / remaining after FI: dopesheet tangent editing;
terrain sculpt brushes depth + grass painting (placement is
procedural scatter today, no paint tool); skinning-weight
painting UI depth; multi-scene editing; place-physics and
benchmark CLIs (editor --bench parity exists via in-engine perf
test, no standalone benchmark CLI); safe-area device simulation
editor overlay (Lua/cvar plumbing exists); in-editor game-test
runner; YAML shortcut catalog; Project Hub templates; baked AO
variants; per-platform texture stacks; Profiler window depth;
shader preset library catalogue; 2D normal maps / shadow
casters for sprites. By design (not feasible in this engine):
iOS export, Web export (Vulkan-only, no WebGPU/Dawn backend),
Metal/D3D11/OpenGL backends, signed .jbundle, encrypted
content, notarized macOS pipeline, HLSL/Metal shader
cross-translation.

Batch FJ (on FI): everything on the FI "remaining" list that is
feasible in-engine. Timeline Custom tangents (per-key in/out
slopes, cubic Hermite evaluation, dopesheet + Annotator tangent
sliders). Terrain grass-density paint mask (uint8 grid persisted
like heights; viewport paint/erase stroke; scatter masked) and
baked AO (4-direction horizon occlusion in vertex tint + Terrain
Tools slider). Sprite normal maps (CSprite "Normal map"; second
descriptor binding, sun-lambert delta in sprite.frag, flat-normal
fallback). Player CLIs: --place-physics [level]
[static|dynamic|kinematic] (adds Rigid Body boxes to Mesh/Model
entities, saves) and --benchmark <secs> (fixed-step sim timing).
Safe-area simulation (deviceWin presets + X/Y/W/H sliders writing
the dev.safeArea cvar, viewport overlay). Test runner per-lane CI
buttons (BLACK_CI_LANES + --skip-build). YAML shortcut catalog
(editor export/import + shipped content/shortcuts.yaml, 25
actions). Project Hub templates (Blank / 3D starter / 2D starter).
Per-platform texture stacks (mobile quality prefers <base>_astc
.btex/.ktx2). Profiler CSV export, user shader presets persisted
to content/shaders/presets.json, skin-weights batch ops
(normalize / smooth x2 / zero bone). fjprobe self-test ok=1
(tangent x=2.50, grass mask 0->0 tris / 255->25600 tris,
place-physics, sprite normal round-trip); fhprobe ok=1
(lattice/mask/cvar/dbg/crowd/bake); CI 13/13 PASS.

Still ❌ / remaining after FJ: sprite shadow casters (sprites
receive 2D light + normal shading, do not cast); binary-FBX
skinned joints/clips via ufbx are coded but still untested (no
skinned FBX sample obtainable in the sandbox — cook verified on
unskinned meshes only). By design (not feasible in this engine):
iOS export, Web export (Vulkan-only, no WebGPU/Dawn backend),
Metal/D3D11/OpenGL backends, signed .jbundle (CRC + optional XOR
today), encrypted content, notarized macOS pipeline, HLSL/Metal
shader cross-translation.

Batch FK (on FJ): binary-FBX skinned path VERIFIED end-to-end
with a real sample (three.js "Samba Dancing.fbx", Mixamo rig):
ufbx cook -> 53 joints, 2 clips ("Take 001" bind take +
"mixamo.com" 18.2 s dance, 546 frames @30 fps), every vertex
skinned (weights normalized, joint ids 0..52) -> CAnimator
playback with correct deformation. Four bugs found and fixed in
the process: (1) blackcook --scale scaled vertices/roots but
not joint bind translations/IBMs, exploding skinned poses at
scale != 1 (now uniform D*M*D^-1 on joint worlds); (2) blackcook
crashed on bare output filenames (unguarded
create_directories("")); (3) CAnimator froze in bind pose for
models without idle/walk/run clips and no graph (now idles on
clip 0); (4) Model::joint() exact-match only, so prefixed rigs
("mixamorig:Hips") resolved to -1 — silently disabling action
layers and hitting UB at a.pos[hips] (now suffix-after-':' match
+ guarded hips writes). Also fixed: absolute paths in
resolve() pass through instead of being mangled under the
project dir (level-stored absolute model paths now load; the
editor's absolute shortcuts.yaml export write actually lands).
CI 13/13 PASS; fjprobe ok=1.

Still ❌ / remaining after FK: sprite shadow casters (sprites
receive 2D light + normal shading, do not cast). By design (not
feasible in this engine): iOS export, Web export (Vulkan-only,
no WebGPU/Dawn backend), Metal/D3D11/OpenGL backends, signed
.jbundle (CRC + optional XOR today), encrypted content,
notarized macOS pipeline, HLSL/Metal shader cross-translation.
