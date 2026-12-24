# JasperEngine check (Dec 2026) — what it is, verified vs claimed, and what's borrowable

Source: <https://github.com/Arakuma-Studio/JasperEngine> (MIT). Investigated by
cloning `main` (HEAD = merge of PR #1523, dated today) and reading code/docs —
claims below are marked *(code-verified)* where I checked the tree, vs
*(README)* where I only have the project's word. Star/fork counts not obtained:
the GitHub API was rate-limited from this sandbox.

## What it is

- A Unity-style 2D/3D engine + editor, fork of [Doriax](https://github.com/doriaxengine/doriax)
  (fork point 2026-09-29, tagged `doriax-base`; MIT) *(code-verified, `NOTICE.md`)*.
- **Scale** *(code-verified)*: 24,864 tracked files. `engine/` + `editor/`
  first-party code (excluding `*/libs/`) ≈ **2.69M lines** (cpp 2.17M + h 517k);
  engine ≈1.24M, editor ≈1.44M. 1,609 `*Test.cpp` files, 225 `.golden` files,
  ~290 editor window files. For scale, BlackEngine `src/` is 8,976 lines.
  This is a broad, heavily agent-assisted codebase (in-repo `AGENTS.md`
  contributor rules, spec/ledger docs under `docs/superpowers/`, `*-LEDGER.md`).
- **Status**: nightly builds only — README itself says "previews rather than
  stable releases; formats are versioned and migrated". Windows editor build
  unsigned (SmartScreen warning); macOS signed/notarized per README *(README)*.

## Architecture (code-verified)

- `engine/` — ECS runtime: `core/` (animation, physics, navigation, particles,
  htmlui, dialogue, localization, net, …), `renders/sokol`, `platform/`
  (`win|linux|mac|apple|android|emscripten|common`), `player/`, `shaderlib/`.
- `editor/` — ~80 subsystems (export, platform/packagers, mcp, vfx, terrain,
  tilemap, undo/command system, build profiles, VCS (git+svn), recorder…).
- `docker/` — per-target build images (`linux`, `web`, `android`,
  `linux-backends`, `gpu-xorg`, `android-emulator`); `tools/build.sh
  linux|web|android|unit-tests`.
- **Rendering via sokol-gfx** *(code)*: one backend layer → D3D11/OpenGL/Vulkan
  (Win), GL/GLES3/Vulkan (Linux), Metal/GL/Vulkan (macOS), GLES3 (Android),
  Metal (iOS), **WebGL2 (web)**. `GRAPHIC_BACKEND` CMake cache var picks it.
  Deliberate constraint: *no compute shaders, no SSBOs* — "nothing a phone or
  a browser lacks"; features are budgeted for WebGL2 first.
- **Physics**: Box2D (2D) + Jolt (3D), Unity Rigidbody fields/joints/callbacks,
  ragdolls *(code: `editor/util/RagdollWizard`, Jolt tests)*.
- **Animation**: Animator controllers (states, blend trees, layers, Avatar
  Masks), humanoid retargeting, pose-to-pose, vertex-animation (VAT) GPU
  crowds, lattice deformers, IK *(code: `engine/core/animation/`)*.
- **World/UI/media**: terrain w/ clipmap LOD, voxel volumes, splines,
  navmesh+crowd+A*, sprites/tilemaps/2D lights (normal-mapped), PBR + cascaded
  shadows + SSR + reflection probes + volumetric fog/clouds, **HTML/CSS UI
  drawn by the engine itself** (flexbox/grid + Lua), SoLoud audio mixer,
  WebM/AV1 video player *(README + code dirs)*.
- **Scripting**: Lua 5.4 (LuaBridge3) **and** C++ scripts compiled into the
  game; Unity MonoBehaviour lifecycle, coroutines/timers, `PlayerPrefs`, JSON,
  HTTP client per-platform, native bridge to Java/Kotlin/Swift/ObjC/JS *(code)*.

## Export — the headline claim, checked

Two build methods *(code-verified in `editor/export`, `editor/platform`,
`docs/shipping.md`)*:

1. **Prebuilt player** (no compiler needed): editor cooks scenes/prefabs to
   binary (`.jscn`/`.jpfb`), writes `game.json` + `content-manifest.json`,
   drops them next to a ready-made player runtime. Seconds; no NDK/Gradle/emsdk.
2. **Compile from source**: exports a CMake project; editor compiles it on the
   host platform + web, other platforms export source for Android
   Studio/Xcode/CMake.

Plus: downloadable **content bundles** (DLC/minigames mounted at runtime,
optionally encrypted), asset stripping, shader-variant warm-up lists,
deterministic output ("two builds of an unchanged project give the same
bytes"), staging-folder swap so failed builds never clobber the last good one,
and a hard rule that a build *fails loudly* rather than shipping with missing
files. Platform code for Android (`AndroidPackager`, templates, emulator
Dockerfile) and iOS (`IosProject.cpp`, `engine/platform/apple`) exists in-tree.

## MCP server (AI-agent angle)

The editor **is** an MCP server: agents create/edit scenes, write scripts,
play the game, inject input, screenshot Scene/Game views. `docs/mcp/TOOLS.md`
is 6,981 lines (442 headings); `editor/mcp/tools/` has 123 tool files — the
"340+ tools" claim is plausible *(README + code)*. Also a CLI surface
(`jasperengine-editor call`) and headless runs. The in-editor AI chat was
removed in favour of bring-your-own-agent. This is the piece most directly
relevant to how BlackEngine is being driven in this workspace.

## CI

Sophisticated *(code: `.github/workflows/ci.yml`, `tools/ci/plan_lanes.py`)*:
diff-based lane planning (tests selected by changed files), merge queue,
advisory vs blocking lanes, Namespace runners, scheduled catch-up runs.
Nightly/release workflows publish the editor downloads.

## Where BlackEngine is stronger (verified gaps in Jasper)

- **No cloth simulation.** Grep for XPBD/verlet cloth in own code: nothing
  (only a `cloth.ogg` swish sound). No grab/stretch/tear, no cloth-liquid
  droplets — Sakura's entire catalogue is outside its scope.
- **No strand hair** (a `hair.glsl` shader include only), no skin-press,
  face-graph/A2F, eye/cornea, tattoo/blood/sweat shader work.
- **No compute path**: sokol_gfx has no compute shaders, so its GPU cloth /
  particles / VAT-style tricks are vertex-stage only, and there's no
  equivalent of BlackEngine's Vulkan compute cloth or planar-mirror pass
  (it does SSR + probes instead).
- Depth-vs-breadth tradeoff is explicit in its own docs: mobile/WebGL2-first
  budgets everywhere. BlackEngine is the opposite point: desktop-Vulkan-first,
  deep character/material simulation, narrow editor.

## Export-target honesty comparison

| Target | JasperEngine | BlackEngine |
|---|---|---|
| Windows | Editor + games, unsigned editor *(README)* | Player + Inno installer compiled; install run on real Windows pending |
| macOS | Editor + games, signed/notarized *(README)* | Mach-O built earlier; not signed |
| Linux | Editor (AppImage/zip) + games | Editor/player built; CI runs here daily |
| Android | APK code + emulator Docker tests in-tree *(code)* | APK tooling; physical-device run pending |
| iOS | Xcode project export in-tree *(code)* | Not started |
| Web | WebGL2 via sokol + emscripten Docker *(code)* | Spike + probes only; Dawn/WebGPU backend planned |

## Borrowable ideas (MIT — legally reusable with attribution)

Ranked by value/effort for BlackEngine:

1. **Prebuilt-player export model** — cook + manifest + player-runtime copy,
   no toolchain at export time. BlackEngine's cook pipeline (`.bmdl`/`.blevel`)
   is halfway there; this kills the cross-compile friction behind the Wine/Inno
   saga and later the web packaging.
2. **MCP server over the editor/Lua API** — scene edit, play, input, screenshot
   as formal tools, instead of ad-hoc CLI flags. Highest leverage for
   agent-driven development of BlackEngine itself.
3. **Deterministic, fail-loud builds** — staging-swap output folders,
   "never succeed with missing files", byte-identical rebuilds. Cheap; makes
   packaging trustworthy.
4. **Docker-per-target builds** (`tools/build.sh web|android|…`) — reproducible
   toolchains for the web/Android targets BlackEngine still lacks.
5. **Diff-planned CI lanes** — `tools/ci.sh` is a fixed 10-step list; lane
   planning by changed files scales as tests grow.
6. **A WebGL2/GLES "lite" renderer behind the existing `gpu.h`** — Jasper
   proves the no-compute design point works; BlackEngine's planned WebGPU
   backend could borrow its budgeting discipline (feature-off = zero cost).
7. Unity glossary/naming discipline and ledger docs — already partially
   BlackEngine practice (`production_readiness.md`).

**Not worth copying**: the sokol swap itself (would sacrifice compute cloth/
mirror), the HTML-UI engine (BlackEngine is ImGui-based), the 2D stack, and
the sheer editor breadth. Replacing BlackEngine with Jasper would delete all
Sakura/cloth/skin work — they're complementary engines, not substitutes.
Jasper could, however, serve as-is for 2D/mobile/web games where BlackEngine
has no offering.

## Adopted into BlackEngine (same day, Dec 2026)

All four ranked items above were implemented (patterns reimplemented in
BlackEngine's own tooling; no Jasper code copied):

1. **Prebuilt-player export** → `tools/package_game.py` (+ `docs/packaging.md`):
   cook/validate, sha256 manifest, player copy, staging swap, deterministic
   (343-file windows payload, byte-identical manifest across runs), `--verify`.
2. **MCP server** → `tools/mcp_server.py` (+ `docs/mcp.md`): 9 tools over
   stdio JSON-RPC; `run_level` verified against the systest level (61/61).
3. **Fail-loud deterministic builds** → packager preflight lists *all* problems
   and never swaps in a bad tree; `tools/build.sh` fails loud per missing
   toolchain. CI `package smoke` lane proves bad-player → failure + old
   output intact.
4. **Docker targets + CI lanes** → `tools/build.sh linux|windows|web|android`
   (web probes reproducible, `WASM_LUA_OK 42` / `MATH_OK dot=32`), `docker/`
   Dockerfiles (linux/web/android — **not yet build-verified**, no docker
   daemon in the sandbox), `tools/ci_plan.py` + `ci.sh --plan` /
   `BLACK_CI_LANES`. Full CI now 13 steps, all passing.
