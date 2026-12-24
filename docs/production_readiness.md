# Production readiness — what's left

Status after the mega-batch and hardening batch (AI, networking,
inventory/quest/dialogue, facial animation, decals/volumetrics, texture
streaming/eviction, FBX/USD import, spline editor, world streaming,
visual-script debugger, localization, analytics, CI, save versioning/atomic
writes, and engine-side screenshots). Every item below was built and compiled
on desktop / Windows / macOS / Android; `tools/ci.sh` currently passes its
build, 48-check systems test, save-migration test, harbour flow test,
deterministic golden screenshot, and localization check (6/6). "Slice" means
a working base with the documented limits — not yet shippable-complete.

## Implemented in this batch (with limits)

| System | What shipped | Known limits |
|---|---|---|
| AI behavior trees + steering | Lua `ai.lua`: selector/sequence/repeat nodes, seek/arrive/separation steering; wired into `npc.lua` crowd | Tree evaluated in Lua per-agent; no visual BT editor; no blackboard debugging UI |
| Networking | UDP host/client (`net.*`): transform STATE replication, client INPUT upstream, EVENT relay, ping | Trusted LAN only — no auth, no encryption, no NAT traversal/relay, no prediction/rollback/interpolation smoothing; entity names must exist on every peer |
| Inventory | `items.json`, count/has/take/weight, save/load roundtrip | No UI in shipped player (Lua/HUD only); no stacking rules beyond weight |
| Quests | `quests.json`, objective chains, completion tracking | No quest log UI; objectives driven from Lua |
| Dialogue | Effects grammar in dialogue lines: `give:`, `quest:`, `track:`, `flag:`; editor Effects field | No branching-choice presentation polish; voice via synthetic wavs |
| Facial animation | `anim.emotion` presets, face solver, `anim.faceGraph` node graphs (text/audio/emotion), `anim.faceStream` Audio2Face-52 clips via `tools/a2f_import.py`, editor Face graph window | No jaw/lip/brow bones on the hero rig (shader/solver driven by design); A2F gives no head pose/eyes — engine adds head/blink/emotion |
| Decals | `CDecal` end-to-end (chunk 2), harbour posters/signs render in player | No decal-atlas packing; projected-plane method only |
| Volumetric fog volumes | `CVolume` ("Fog Volume"): camera-inside-box raises fog density; editor creation; harbour `DockMist` | Volume **color is authored but not yet plumbed to the renderer** (fog color stays sky-derived); density-only approximation of the raymarched fog in the outline pass |
| Texture streaming | Budget accounting + async prefetch pool + LRU eviction with frame-stamped retirement (graveyard flushed after the fence ring); Lua `gfx.texBudget/texStats/texPrefetch` (texStats also reports evictions) | A single texture larger than the whole budget still falls back to a placeholder; the prefetch pool's compressed bytes are not budget-counted |
| FBX/USD import | `blackcook model` ASCII FBX + USDA/USD parsers; verified on cube/tetra samples | **ASCII only** — binary FBX/USDC are rejected with re-export guidance; no skinning/animation/material-textures in the new path |
| Spline paths + editor | `CPath` Catmull-Rom splines w/ arc-length table; Lua `spline.*`; editor "Create → Spline path" (root + 4 points) and teal viewport overlay | Editor overlay only (player doesn't draw debug curves, by design); no editor handles for tension/loop editing beyond transform |
| World streaming | `game.stream/unstream` (`loadAdd`/`unloadTag`), id remapping, `[stream]` logging | No async loading (synchronous hitch on add); no streaming volume triggers — Lua/editor driven |
| Visual scripting debugger | Breakpoints (sticky pause), step, trace ring buffer; `vsdbg.*` Lua API; editor Tools window | Editor window compiled and logic-tested via Lua; not yet exercised interactively in the editor GUI |
| Localization | `content/loc/<lang>.json`, fallback lang → `en` → key; `loc.*` Lua API; en/fr tables; `tools/loccheck.py` extraction/coverage check wired into CI | No plural/gender rules, no RTL/CJK font shaping or fallback |
| Analytics | Local JSONL queue (cap 1000, 30 s flush) to `<writeDir>/analytics.jsonl` | **Local only** — no network endpoint/SDK, no consent/privacy flow |
| Physics grounding | Substepped `CharacterVirtual`, slab collision for plane meshes; harbour/systems/nettest ground bodies restored (53 in harbour) — player verified standing in harbour screenshot | Levels must author `Rigid Body` on floors; a missing ground body still fails silently (player falls) |

## Not implemented / remaining for production

### Platforms
- **iOS target** — no Xcode project/signing pipeline yet; needs a macOS+Xcode host (we cross-compile macOS binaries from Linux, but iOS device/simulator validation and notarization are still open). Touch input exists but is untested on iOS hardware.
- **Web build** — largest remaining port: Emscripten/WASM build, Vulkan→WebGPU (Dawn) layer, canvas/asset streaming. Feasibility spike done (Dec 2026): [`web_build_spike.md`](web_build_spike.md) — Lua (32 files) and core math compile to wasm and run under Node (emcc 7.0.5); the GPU backend swap (78 `vk*` calls, 79 SPIR-V shaders → WGSL) is the remaining work. `BLACK_WEB` CMake gate fails fast until phase 1 lands.
- **Store packaging** — Windows installer now compiles (see Partials); prebuilt-player packaging landed (`tools/package_game.py`, [`packaging.md`](packaging.md): cook+manifest+player copy, deterministic, fail-loud staging swap; windows payload 343 files verified); macOS shipped as raw binary (packager emits a minimal unsigned `.app`); no code-signing/notarization automation; Linux has no `.deb`/AppImage/Flatpak; Android APK is signed but store submission (AAB, Play requirements) not wired.
- **Real-GPU validation** — all rendering verification so far is llvmpipe (software Vulkan). No frame-time/memory data from real desktop GPUs or mobile SoCs; mobile FSR defaults are set but unverified on device.

### Partial implementations (honest status)
- **Tattoos / skin FX** — editor shadergraph presets for sweat (droplet cells, low roughness) and dirt (grime), plus a tribal tattoo texture and blood splatter running on the decal system with bone attachment. Blood decals work well; tattoo quads follow their bones correctly, but final on-skin orientation per bone needs one editor tuning pass — flagged honestly rather than claimed finished.
- **Skin deformation** — foot-load only (toe splay/press + hip settle in `CFootIK`); no general soft-body skin press.
- **Euphoria ragdoll** — procedural push/lean reactions exist; a full Euphoria-style muscle layer is not implemented.
- **Motion matching** — runtime exists and is verified in isolation; a production demo (matching resources on the hero character) is still pending.
- **GTA-style crowds** — NPC traits/dialogue/steering and nav crowd agents (128 max) exist; a full city-crowd system is not implemented.
- **TENKOKU astro features** — 24 h sky, multi-layer clouds, weather states and moon disc are in; lat/long astro, year cycle/precession, lunar phases, aurora, solar eclipse and weather audio remain open.
- **KTX2 Basis** — KTX2 containers (ASTC/BC/uncompressed) read directly and `blackcook` writes ASTC KTX2; Basis Universal payloads (ETC1S/UASTC) are recognised but not transcoded yet.
- **Networking hardening** — loopback tests pass; non-loopback networking is untested, and auth token / encryption / interp-smoothing hardening is open.
- **Binary FBX / USD-C** — ASCII FBX and partial USD import exist; binary FBX and USD-C are not implemented.
- **Cloth-liquid / wrap** — both implemented: cloth-liquid droplets (see below) and cloth wrap/pull-straps (knit pulled around a rigid-body pole stays wrapped under tension; verified in shoetest via `cloth.near/bounds`, capture `sakura_captures/shoe_wrap.png`).
- **Windows installer compile** — DONE in the Linux sandbox via Wine: `projects/glasshouse/dist_installer/GlasshouseSetup1.0.exe` (27.4 MB) compiled with ISCC 6.4.0 (extracted via innoextract, run under Wine-GE wow64); payload verified with innoextract (343 files incl. `Glasshouse.exe`, `black.project.json`, merged content). Recipe in `inno_setup/README.md`. Still pending: running the installer itself + SmartScreen signing on a real Windows host (the sandbox Wine lacks the i386 X11/FreeType stack for the GUI installer stub).

### Engine robustness
- CI harness exists (`tools/ci.sh`, **13 steps**: build + systest + migtest + flowtest + advtest + shoetest + parlourtest + ai-ping + golden + loccheck + ci-plan self-test + MCP self-test + package smoke, all passing Dec 2026). Diff-based lane planner (`tools/ci_plan.py`, `ci.sh --plan`, `BLACK_CI_LANES` filtering) and an MCP server over the editor/player CLI (`tools/mcp_server.py`, [`mcp.md`](mcp.md)) landed with the JasperEngine tooling slice (see below). Golden capture is engine-side (`--step` + `--frames` + `--shot`) and was bit-identical across repeated captures (0/921600 pixels differ). Still to add: a hosted runner on a real GPU (goldens are per-machine) and editor smoke tests.
- Crash reporter is local-only; `tools/symbolicate.py` resolves reports against the matching unstripped binary locally. No upload/symbol-server for shipped builds (and release binaries are built without debug line info).
- No memory-allocator tracking or GPU profiling in release flows.
- Binary FBX/USD(C) import, morph targets in the new import path, and texture-variant authoring (ASTC/KTX2 generation beyond the cooker) are open.
- Networking production hardening: auth, encryption, lag compensation/rollback, dedicated-server model.
- Save format versioned (slot files carry "v":2, legacy = v1; `save.version()`/`save.loadedVersion()`; game migrators via global `onSaveMigrate(state, fromVersion)` applied on first state access after a load; flat `game.store` file stamped `__v`). Slot and flat-store writes are atomic via same-directory `.tmp` + rename (with POSIX file `fsync` where available); the migration E2E checks that no temp file remains. Cloud saves still best-effort/no-op backends; saves are unencrypted local files.
- Accessibility: inputmap exists as data but there is no in-game rebinding UI, text scaling, or colorblind modes.
- Localization production tooling: extraction/coverage done (`loccheck.py`); plurals, RTL shaping, font fallback remain.
- Analytics/crash aggregation endpoint + consent flow.
- Live-ops: patching/updater, DLC mounting.
- Editor maturity: source-control integration, undo-depth audit. (Build Profiles / Player Settings UI landed: Tools > Build profiles — platform, quality preset, scene list with boot scene, scripting defines, inputmap file, main-menu toggle; Apply writes black.project.json, Build drives the cooker/cross builds, "Write build script" emits a reproducible shell script. Player boots into a main-menu shell when enabled — Play + scene list + Settings page (persisted to saved/settings.json) + Esc-to-menu; Project Settings and Preferences dialogs landed with the scene/game-shell slice; Lua reads the profile via game.preset()/game.define()/game.defines(). VS debugger window now exercised.)
- Harbour interact→dialogue→quest and crate-crime→witness→wanted flows are now exercised end-to-end by the automated flow test (`flow_test.lua`, drives real input paths via `input.press/release` injection + `char.warp`). Networking over a real (non-loopback) network is still untested.

### Already good (verified earlier, unchanged)
Terrain + heightfield editing, skeletal retargeting, motion matching,
spring bones/hair, shader-graph presets, save-game basics, FSR 0–4,
video/KTX2/ASTC textures, cloth, plugins, realtime script reload, input
action maps, Build Profiles + player main-menu shell, Android APK packaging.
See docs/mainmenu_bp.png (player menu) and the generated
projects/glasshouse/build_Desktop__dev_.sh (sample profile build script).

## Scene/game-shell slice (Dec 2026) — adventure prototype + menu/settings/tutorial/installer

Research-first programme opened with `docs/mega_batch_research.md` (prototype→finished art discipline,
Audio2Face-3D findings, Take-Two patent leads for NPC design, Aura-style engine AI analogue,
Marschner+Kajiya-Kay hair, Uncharted-style rigging/cloth). First slice (user-locked: scene/game shell,
native face runtime + Audio2Face import later, CC0-only assets, local+API engine AI later):

- **Adventure prototype** (`content/levels/adventure.blevel`, from Harbour Dusk): find 2 brass keys
  (fountain + crate yard) → sealed gate by the bell tower sinks → open the sea chest (lid/gold animates).
  Director script `adventure_game.lua` keeps harbour's NPCs/dialogue/crime loop; new CC0 cobblestone
  plaza texture (Poly Haven `cobblestone_floor_03`, cooked col/nrm/orm; provenance in
  `content/docs/cc0_provenance.md`). E2E `adventure_test.lua` passes 5/5 headlessly and runs in CI.
- **Main-menu Settings page**: quality preset, render scale, FSR mode/sharpness, shadows + shadow-map
  size, TAA, fullscreen (live on desktop), master/SFX/UI/ambience/music volumes. Persisted atomically to
  `saved/settings.json` and applied at boot + live (`UserSettings` in `app.cpp`); `sound.master(v)` Lua
  binding added. Verified by X11 capture + an actual click writing the file.
- **Editor**: Project Settings dialog (product/company/version/bundle id, boot scene, quality, main menu,
  default window size/fullscreen, defines, inputmap → `black.project.json`), Preferences dialog
  (autosave, snap steps, viewport defaults, tutorial-on-open → `saved/editor_prefs.json`), dockable
  **Getting started** tour window, richer About. Palette commands + Help/Edit/Tools entries wired.
- **Desktop player**: default window size + fullscreen from Project Settings, `--fullscreen` flag,
  `--size` still wins; live fullscreen toggle never fires during `--shot` captures.
- **Screenshot orientation fixed**: engine `--shot` copy no longer row-flips (the old flip was wrong for
  Vulkan→file output; goldens only ever compared two identically flipped captures). Golden reseeded
  (md5 `ec72b0ad…`), sky now at top.
- **Windows installer**: `projects/glasshouse/inno_setup/Glasshouse.iss` + License + README (per-user
  install, merged engine+project content, optional compile-time code signing via `SignTool=mysign` +
  `/DSIGNTOOL=1`). Not compiled in this sandbox (no ISCC/Wine) — compile on Windows per the README.
- **CI is now 7 steps, all passing**: build, systest **49/49** (incl. `sound.master`), migtest, flowtest,
  **advtest 5/5**, golden, loccheck. Cross-builds re-verified: Windows PE32+ 6.4 MB, macOS Mach-O x86_64
  5.8 MB, Android `libblack.so` 4.2 MB, signed APK 34 MB / 315 entries (adventure level + new textures inside).
- `docs/getting_started.md` landed (Unity-style tour; Help → Getting started mirrors it in-editor).
- **Face runtime + Audio2Face import**: `anim.faceGraph(path)` runs a node graph (text visemes at
  0.085 s/char + wav envelope + emotion brow, merged into jaw/lip envelopes at 50 Hz) and
  `anim.faceStream(path)` plays an ARKit-52 clip reduced to jaw/lip/brow. `tools/a2f_import.py` converts
  Audio2Face-3D CSV/JSON exports (52 channels @30 Hz, fps inferred from timestamps) to `.face.json`.
  Editor: Tools → Face graph (node chain canvas, add/remove text/audio/emotion nodes, assign to Animator).
- **NPC personality traits**: `Sociability` / `Talkativeness` / `Perception` on `CNpc`, wired into
  `npc.lua` (curiosity-scaled wander/greeting range, perception-squared witness radius + commit threshold,
  report-to-guard rules, talkativeness ambient barks). Authored per-NPC in harbour/adventure levels.
- **Engine AI assistant** (`src/runtime/aiassist.*`): plain-socket HTTP client (no libcurl dependency) for
  Ollama (`/api/chat`) and OpenAI-compatible endpoints (LM Studio `:1234/v1`, custom bases) with
  chunked-response decoding and async polling. Editor window (Tools → Engine AI assistant) has Ask/Plan/
  Agent modes and gated tool proposals (`create_entity`, `open_level`, `scene_summary`, `delete_selected`)
  applied only on an explicit Apply click. API keys live in memory or `BLACK_AI_API_KEY` env only —
  `saved/ai_config.json` persists provider/base/model, never the key. `https://` bases are rejected
  (use a local http endpoint or proxy). Headless check: `blackplayer --aiping "msg"` (CI step 3c against
  `tools/mock_ai.py`).
- **Animation controller**: runtime states + parameter/exit-time transitions with smoothstep fades in any
  animation graph (`states[]`/`start`/`transitions[]`; `Speed`/`Grounded` auto-fed, custom params via Lua
  `anim.param`); `anim.graph(ent[, path])` switches graphs at runtime. Editor: Tools → Animation
  controller (state canvas with transition arrows, state/transition editors, live parameter tweaking).
  Example: `content/anim/controller.json`; systest covers Idle→DanceFast→Idle on a custom param.
- **Heroine hair/skin/eye/cloth shader pass** (`shaders/mesh.frag`, recompiled with glslc): skin gains
  thin-feature backlight transmission + slightly deeper wrap; hair gains a crisper tinted primary lobe and
  a wide third Kajiya-Kay lobe (less blown-out blonde); EYE shading (was falling through to generic GGX)
  gets a dedicated wet-cornea clearcoat with sharp env reflections; cloth sheen width now follows
  roughness. The cooker's garment classification now emits `SH_FABRIC` for skinned worn cloth (eyelets/
  snaps excluded); shipped petite models patched to match (sweater, denim, canvas, beanie, shorts).
- **CI is now 8 steps, all passing**: build, systest **58/58** (adds face graph/clip, controller
  transitions, `anim.graph`), migtest, flowtest, advtest, **ai-ping mock round-trip** (both provider
  shapes), golden (886 px drift from the shader pass, within tolerance — no reseed), loccheck.
  Cross-builds re-verified: Windows PE32+ 6.5 MB, macOS Mach-O x86_64, Android `libblack.so` 4.2 MB,
  signed APK 35.2 MB / 319 entries.

Next slices from the research programme: motion-matching resources on the hero character, full
Euphoria/Jolt muscle layer, physical-device Android run, Inno compile + Steam packaging on Windows
hardware, hosted real-GPU CI.

## Sakura Rabbit technique slice (Dec 2026) — shoe fitting, foot load, dissolve, glitch, interactive knit

Researched the full @sakurarabbit6708 catalogue (incl. the linked `_Dv-Ieg7nj0`, "leave a shoe nearby
and the foot finds it and puts it on by itself"); technique-to-engine mapping in
`mega_batch_research.md` §12. Implemented and verified this slice:

- **Automatic shoe fitting** (`levels/shoe_test.blevel` + `scripts/shoe_fit_test.lua`): the foot seeks a
  nearby shoe via scripted foot-plant targets (`anim.ikFoot`, weight-ramped), the shoe turns to meet the
  foot, inserts, then equips to the `RightFoot` socket and follows it. 10-check E2E (render-loop,
  fixed step — cloth/IK need real frames, `--sim` does not draw) runs in CI as `shoetest`.
- **Foot load deformation** in `CFootIK`: idle sway/stance phase drives per-foot load → toe splay +
  press-flat on the `ToeBase` joints and a small hip settle. Skeletal approximation of her soft-tissue
  compression (toes spread, arch flattens, heel/ball compress).
- **Interactive cloth grab** (`cloth.grab/drag/letgo/strain`, Lua + C++ backend): grab the vertex nearest
  a world point, drag it as a substep-lerped pin target, read back peak strain % + tear count. New
  **Stockings** fabric preset (`FABRICS[8]`): light, very stretchy knit that tears into runs through the
  existing strain-split tear. Demo: grab → stretch under tension → overload tear → `cloth.reset` repair.
- **Material Dissolve**: `Mesh.Dissolve` (0..1) thresholds on shader-graph alpha noise with a hot edge
  glow (shared `MaterialPush.fx` channel). The `dissolve` subgraph preset bakes noise into graph alpha;
  `tex/dissolve_noise.btex` ships cooked for direct assignment.
- **Interactive glitch** post FX: `gfx.glitch(amount)` in Lua and `BLACK_GLITCH` env at boot; slice
  tears, RGB fringing, static and burst-invert in `postprocess.frag`. At amount 0 the pass is
  pixel-identical to before (golden still 886 px — no reseed).
- **Foam**: `foam` subgraph preset (bubble-cell pattern shading into roughness for the wet sheen) +
  cooked `tex/foam.btex`; the editor Shader Graph window lists `foam` and `dissolve` presets.
- **CI is now 9 steps, all passing**: build, systest **59/59** (adds `gfx.glitch` round-trip), migtest,
  flowtest, advtest, shoetest (pass=10), ai-ping mock, golden (886 px), loccheck.

Not carried over from her catalogue at that point: foam soft-intersection blending against skin,
adaptive heel-height rig (the demo uses an authored shoe), toon-rain and Holo-Window post passes.
The fluid layer on cloth has since landed as its own slice (see Cloth-liquid droplets below).

## Round 2 (Dec 2026) — mirror, glass/tequila, skin FX, full lights, weather/time, TENKOKU review, full audit

Full report: [`audit_round2.md`](audit_round2.md). Highlights: planar **Mirror** shading
(real reflected render, projective sampling; single surface, centre-based clipping —
oblique clipping TODO); **Spot/Area lights** with cone+penumbra alongside Point and the
directional sun; **weather system** (clear/cloud/rain/storm/snow, wetness-driven gloss,
rain/snow streaks, sky cloud cover) + Lua `weather.*` API; harbour **reflective puddles**
+ splash rings; **wine glass + tequila** (counter-rotating liquid, caustic web, condensation
droplets that slide/drip/land as wet decals); **skin sweat/dirt** shadergraph presets +
tattoo/blood decals (placement orientation per-bone still needs an editor tuning pass).
Demo: `levels/parlour.blevel`, CI step `parlourtest` (14 checks). CI total: pass=10 fail=0.
Found in the catalogue re-check but NOT implemented at round-2 time: cloth-liquid droplets on
stockings (since delivered — see below) and cloth wrap-obstacles/pull-straps. TENKOKU techniques
reimplemented natively (weather/clouds/time); lat-long astro, year cycle, aurora, eclipse and
weather audio remain open.
Known workaround: `renderer.cpp` is compiled at -O2 per-file because GCC -O3 mis-folds the
mirror gate and deletes the pass (see audit doc).

## Cloth-liquid droplets (Dec 2026) — Sakura fluid layer

Droplets live on the cloth mesh graph (vertex + edge parameter) and ride the solver's readback
positions: they slide downhill along the surface tangent between neighbours, gated by per-liquid
surface tension / viscosity; merge on contact; shed small trail droplets behind them (volume is
paid by the parent); drip from boundary/hem vertices once volume passes a per-liquid threshold;
and are flung free when local max-edge strain beats the liquid's hold (water 40%, blood 60%,
lotion 85%), then free-fall stretched along their velocity and splash out through the world
particle burst at the floor. Rendered as stretched spheres aligned to travel, offset along the
surface normal. Lua: `cloth.drop(e, "water"|"blood"|"lotion", n)` (spawns at the grab vertex and
its neighbours while grabbed, else on the top band), `cloth.drops(e)`, `cloth.falling(e)`,
`cloth.dropY(e)`, `cloth.wipe(e)`. Graph topology is rebuilt when tearing changes the vertex
count; cap 240 droplets per cloth.

Verified in `shoe_fit_test.lua` (shoetest now 17 checks): 12 droplets spawn on the top band
(y0=2.08), slide to minY=0.84 over 2.2 s with trails/merges, wipe clears them, spawn-at-grab
works, and a hard haul (strain 46.7%) flings droplets free (11 airborne at once). Capture:
`sakura_captures/shoe_droplets.png`. Limits: no persistent floor wet decal after splash;
trail droplets re-merge into a slow parent; droplet-vs-skin/body collision is not modelled
(droplets ride the cloth graph only, then fall to y=0). Cloth wrap/pull-straps (the other missed
Sakura demo, `UocmrQpvmK8`) landed alongside it: `shoe_test` gained a rigid-body WrapPole and
wrap stages — grab the bottom-left corner, pull it east/south around the pole, and the knit stays
wrapped under tension (strain 64%; surface contact proven by `cloth.near` on the pole's west/
front/east faces, ≤0.058 m). Shoetest is now 19 checks. Full catalogue re-check + status
reconciliation: [`audit_round3.md`](audit_round3.md).

## Tooling slice (Dec 2026) — borrowed from JasperEngine

From the JasperEngine investigation ([`jasper_engine_check.md`](jasper_engine_check.md)),
four shipping/tooling patterns were adopted (MIT codebase; patterns reimplemented, no code copied):

1. **Prebuilt-player packaging** — `tools/package_game.py`: validates/cooks the
   project (right-platform player magic check, scenes parse, shaders present),
   merges repo-root `content/` as the Inno script does, writes a sorted
   sha256 `content-manifest.json`, and stages-then-swaps output. Deterministic
   (identical manifest hash across runs), verifies before swap, refuses output
   inside the project, `--verify` re-hashes (tamper = failure). Windows package
   = 343 files, matching the Inno payload. macOS target emits a minimal `.app`.
2. **MCP server** — `tools/mcp_server.py`: stdlib-only MCP over stdio with 9
   tools (`status`, `list_levels/scripts`, `api_search`, `run_level` headless
   with screenshots, `package`/`verify_package`, `ci_plan`, `run_ci`). Verified
   end-to-end: protocol self-test in CI, plus `run_level` on systems level
   returning `[systest] DONE pass=61 fail=0`.
3. **Fail-loud deterministic builds** — packager never reports success with
   holes and never clobbers a good output on failure (CI package-smoke lane
   proves it with a bad-player run); `tools/build.sh` names the missing
   toolchain and exits non-zero.
4. **Per-target builds + CI lanes** — `tools/build.sh linux|windows|web|android`
   (web = reproducible Emscripten probes: `WASM_LUA_OK 42`, `MATH_OK dot=32.000000
   cross=-3,6,-3`; full port still needs the Dawn backend), `docker/` images for
   linux/web/android (**authored, not yet build-verified** — no docker daemon in
   the sandbox), and `tools/ci_plan.py` diff-based lane planning wired into
   `ci.sh --plan` / `BLACK_CI_LANES`. Full CI: **pass=13 fail=0**.

## Editor redesign slice (Dec 2026) — Jasper editor systems, BlackEngine identity

Studied JasperEngine's editor (`Theme`, `layout/`, `editor/window`) and adapted its systems,
keeping BlackEngine's editor identity (frameless title bar, top-bar menus, Phosphor icons,
unified Viewport, graph editors, snapshot undo). Full inventory + per-window disposition:
[`editor_redesign.md`](editor_redesign.md). Captures: `sakura_captures/editor_dark2.png`,
`editor_light2.png`, `editor_prefs_light.png`.

- **Dark + light themes** — tokenized palettes (34-entry table per theme) + `applyThemeColors()`
  for hardcoded shell colors; toggle in View menu / Preferences > Appearance /
  `BLACK_EDITOR_THEME`; persisted (`theme`, `uiScale` in `saved/editor_prefs.json`).
  Play-mode title-bar tint (Jasper `setPlayModeTint`). Jasper itself is dark-only;
  light mode is the addition.
- **Layout presets + persistence** — per-project `.blackeditor/imgui.ini` (was disabled),
  named presets (`.blackeditor/layouts/*.layout.json`, filtered ini + panels + variant),
  built-ins Default/Wide/Compact, modified tracking with save-first switch prompt.
- **Window menu/panel registry** — all docked panels toggleable; all floating editors listed.
- **New panels** — Undo History (snapshot stack, click-to-jump), camera Bookmarks
  (Ctrl+1..4, persisted), Statistics frame-time graph; status bar gains layout preset
  + err/warn counts; top bar gains Select/Move/Rotate/Scale tools (Q/W/E/R);
  Ctrl+Shift+S Save As; Shortcuts dialog extended.
- **CI now compiles `blackeditor`** in the build step (13/13 passing) so editor
  regressions fail the build. One bug caught by capture testing: ImGui 1.93's
  `SaveIniSettingsToMemory` buffer is context-owned — freeing it corrupts the heap.

Roadmap: rebindable shortcuts, animation clip timeline editor, terrain sculpt/generate,
particle/VFX designers, audio mixer, skinning/VAT/title-designer editors (see
`editor_redesign.md`). Engine depth work follows the editor shell.

## Suggested next order
1. Move `tools/ci.sh` onto a hosted runner with a real GPU; add editor smoke tests (biggest remaining risk-reducer).
2. Binary FBX/USDC support (asset pipeline completeness). Texture eviction landed with the hardening batch.
3. Networking hardening pass (auth token + encryption + interp smoothing).
4. iOS target skeleton on a Mac host; web build per `docs/web_build_spike.md` (probes done; WebGPU backend is the remaining port).
5. Store packaging/signing automation (notarization, signing identities, upload).
