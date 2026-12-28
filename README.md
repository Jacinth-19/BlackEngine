# Black Engine

A small Vulkan PBR engine with an editor, a sample game (Glasshouse) and its own Android build tool.

## Screenshots

<video controls muted loop playsinline poster="docs/media/glasshouse.jpg" src="docs/media/blackengine_trailer.mp4" width="720"></video>
*Black Engine trailer (30 s) — the Glasshouse sample game and the engine itself, captured in-engine: flythrough, interiors, character walk cycle, FBX dance, ocean shader and the editor. Music: "Carefree" by Kevin MacLeod (incompetech.com), CC BY 4.0 - details in docs/media/music/LICENSES.txt.*

<video controls muted loop playsinline src="docs/media/short_glasshouse.mp4" width="280"></video>
<video controls muted loop playsinline src="docs/media/short_fbx_dance.mp4" width="280"></video>
*Vertical shorts — Glasshouse orbit and the FBX dance (full vertical stills: `glasshouse_vertical.jpg`, `fbx_dance_vertical.jpg`). Music: "Wallpaper" and "Itty Bitty 8 Bit" by Kevin MacLeod, CC BY 4.0.*

![Glasshouse courtyard](docs/media/glasshouse.jpg)
*The Glasshouse sample level — glass-pavilion courtyard through the full PBR pipeline (cascade shadows, GI probes, sky/fog).*

<video controls muted loop playsinline poster="docs/media/glasshouse.jpg" src="docs/media/glasshouse_flythrough.mp4" width="640"></video>
*Glasshouse courtyard flythrough — eight in-engine viewpoints orbiting the pavilion.*

![Glasshouse low angle](docs/media/glasshouse_low.jpg)
*Low angle at the pavilion — cascade shadow quality and glass.*

<video controls muted loop playsinline poster="docs/media/fbx_dance_poster.jpg" src="docs/media/fbx_dance.mp4" width="480"><img src="docs/media/fbx_dance.gif" alt="FBX skinned animation"></video>
![FBX skinned animation (GIF)](docs/media/fbx_dance.gif)
*A real Mixamo FBX ("Samba Dancing", 53 joints) cooked through the binary-FBX path (`blackcook model in.fbx out.bmdl`) and played back through the Animator — skinning, clips and root motion verified end-to-end.*

![BlackEngine main menu](docs/media/menu.jpg)
*Main menu of the Glasshouse sample game.*

![Ocean shader](docs/media/ocean.jpg)
*Ocean — Gerstner-wave shader on the `COcean` component, with depth colour and foam.*

![Shoe fitting](docs/media/shoe.jpg)
*Shoe-fitting test scene — skinned character controller mid-stride, cloth sheet and dissolve materials.*

![Shoe fitting walk cycle](docs/media/shoe_walk.jpg)
*Walk-cycle fitting session — skinning, cloth and the shoe system.*

<video controls muted loop playsinline poster="docs/media/editor.jpg" src="docs/media/editor_tour.mp4" width="720"></video>
*Editor tour (15 s) — the real Black Editor driven live: hierarchy and viewport, the Inspector, the Window menu, the audio mixer. Music: "Carefree" by Kevin MacLeod, CC BY 4.0.*

![Editor Inspector](docs/media/editor_inspector.jpg)
![Editor Window menu](docs/media/editor_window_live.jpg)
*Inspector on the Player entity (script events, Transform, Character component) and the Window menu with 40+ tools.*

![Editor viewport](docs/media/editor.jpg)
*Editor — glasshouse level with Scene/Game viewport tabs and the axis gizmo.*

![Editor Window menu](docs/media/editor_window.jpg)
*Window menu — Scene Check, Mesh Audit, Audio Mixer, Saved Data, Localization, Test Runner, Device Profiles and more.*

![Assets panel](docs/media/assets.jpg)
*Assets panel — level thumbnails rendered from each level's own Game-view camera; scroll the wheel over the grid to resize items.*

## Run
    bin/blackeditor [project]            # default: projects/glasshouse
    bin/blackplayer [project]            # --touch shows the phone controls, --mobile uses the phone render settings

Game: WASD move, mouse look, left click fire, right click aim, Space jump, Shift sprint, C outfit. Gamepads work.
On a phone: left thumb moves, right thumb looks, buttons fire / aim / jump / outfit.

## Build for desktop
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j

Needs a C++20 compiler and, on Linux, the X11 or Wayland development packages.

## Cross-compile with Zig (Windows / macOS, from Linux)

    # Windows x86_64 -> bin/*.exe
    BLACK_ZIG=/path/to/zig cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=$PWD/tools/zig-toolchain.cmake -DZIG_TARGET=x86_64-windows-gnu
    BLACK_ZIG=/path/to/zig cmake --build build-win -j

    # macOS x86_64 -> bin/macos/ (prebuilt GLFW + MoltenVK in third_party/prebuilt/macos, framework .tbd stubs)
    BLACK_ZIG=/path/to/zig cmake -S . -B build-mac -DCMAKE_TOOLCHAIN_FILE=$PWD/tools/zig-toolchain.cmake -DZIG_TARGET=x86_64-macos.12.0-none -DBLACK_MACOS_PREBUILT=ON
    BLACK_ZIG=/path/to/zig cmake --build build-mac -j

The macOS binaries are Intel (they run on Apple Silicon under Rosetta); `libMoltenVK.dylib` and
`MoltenVK_icd.json` are copied next to them automatically. Audio is silent in the cross build
(CoreAudio headers are not available to the Linux->macOS toolchain). A native macOS build in Xcode/
CMake with the real SDK needs neither the prebuilt libraries nor the stubs: just configure normally.

## Build for Android (no Gradle, Java, SDK or Android Studio)
    pip install cryptography
    python3 tools/blackdroid.py all      # setup + build + package -> projects/glasshouse/dist_android/Glasshouse.apk
    python3 tools/blackdroid.py package  # content changes only, about 10 s
    python3 tools/blackdroid.py run      # install and launch over adb

The same commands are in the editor's Tools menu. The APK targets Android 17 (API 37) with predictive back enabled, and needs Android 9 or newer
(minSdk 28), a 64-bit ARM CPU, Vulkan 1.1 and ASTC.
It is signed with a debug key kept in `.cache/blackdroid`; set `android.keyfile` in `black.project.json` for a release key.

## Add content
    bin/blackcook model in.glb out.bmdl [--tris N] [--texmax N] [--anim clips.glb]
    bin/blackcook texture in.png out.btex col|nrm|orm [max]
    bin/blackcook texture in.png out.ktx2 col|nrm|orm [max]   # Khronos KTX2 (ASTC 6x6)

`projects/glasshouse/tools/make_level.py` regenerates the four levels and **overwrites edits made in the editor**.

## Cloth
A learned GPU solver: [three-drape](https://github.com/serdarozturk/three-drape) (Serdar Öztürk, after NeDO), ported from WebGPU to Vulkan compute. Open `levels/cloth.blevel` for examples.

- **Create > Cloth sheet, Flag, Curtain or Skirt**, or add a *Cloth* component. Colour and texture come from the *Mesh* component next to it. Shape *Model* turns a small model (at most 4000 points) into cloth.
- **Fabrics:** cotton, silk, denim, leather, nylon, wool. Choosing one fills in the numbers below it; set *Custom* to keep your own.
- **Collides with** rigid bodies (box, sphere, cylinder, torus, cone; imported models by their own triangles) and animated characters (their real skinned surface). *Ignore arms* helps skirts. *Self collision* is optional and costs the most.
- **Clothes:** make the cloth a child of the character, add *Attach to bone* and tick *Character axes*.
- **Wind** is set on *Sky and sun*, with heading and gusts.
- **Preview** in the inspector runs one cloth without playing the level.
- **Lua:** `cloth.hit(x,y,z, dx,dy,dz, length, push)`, `cloth.blast(x,y,z, radius, speed)`, `cloth.release(id)`, `cloth.pin(id)`, `cloth.reset(id)`, `cloth.wind([x,y,z])`.
- **Cost:** 500 moving points is a cautious guess for a phone, not a measurement: use the speed test below. Cloth out of view or past *Active distance* sleeps. On phones, when cloth passes 5 ms it takes fewer steps, then fewer iterations, then only the two nearest pieces move.
- **Pushing:** dynamic bodies feel the solver's contact forces (about two frames late), so cloth can catch, carry and slow things. *Push objects* scales it, 0 turns it off. Animated characters lean away from it and, with a *Character* component, are moved by it (heavier *Mass*, less movement). What a character wears does not push the character.
- **Tearing:** set *Tears at stretch (%)* above 0. Overstretched cloth splits along its edges, and `cloth.hit` cuts it. `cloth.cut(x,y,z, radius)` cuts from Lua, `cloth.reset(id)` mends. Buffers grow as needed, up to 9000 points per cloth.
- **Cloth on cloth:** *Collide with other cloth*. Of two pieces that meet, the outer one bends around the other and presses on it. Contact looks further ahead the faster they move, and a point that slips through is brought back.
- **Under heavy things:** a dynamic body stops short of the floor by the thickness of the cloth under it, so the cloth is not squeezed through.
- **Limits:** three or more loose sheets that end up crumpled in one heap still get tangled. Kinematic bodies do not leave room for cloth. Glass panes count as solid until they break.
- **Speed on a real device:** tap the gauge icon (`"performanceReadout"` in `black.project.json`; F3 on desktop), then *Test cloth speed* (F4, or `--bench`). It reports how many points fit in 5 ms. Turn the icon off before release.
- **Check the solver:** `bin/blackplayer --clothtest` compares it with upstream's CPU solver. `shaders/cloth/generate.ts` rebuilds the shaders (needs `tsx`, `three` and `naga`).

- **Dancer:** `anim/dancer.json` shows how to play one full-body clip (`"idle": {"clip": ..., "travel": true}`). The gown is two *Tube* cloths, a fitted bodice and a free skirt.

## PCG buildings
**Create > PCG building** adds a seeded procedural building: walls with punched window/door openings,
stairs, partitions, flat/gable/hip/pyramid roofs, foundations and scatter. It rebuilds when the seed
or size changes, and has matching Jolt collision and baked-GI contribution. Test scene:
`projects/glasshouse/content/levels/pcg.blevel`.

## Model collision
A *Rigid Body* on an imported model uses the model's triangles when static, and its convex hull when dynamic or kinematic (dents and holes are filled in). Models are reduced to at most 5000 triangles for this. Tick *Simple box* for the old, cheapest shape.

## Layout
`src/core`, `src/runtime` engine · `src/editor` editor · `src/platform` entry points · `src/cook` asset cooker · `shaders/user` the supplied sky, outline and post shaders, unmodified (`shaders/build.py` patches copies).

Models and textures in `projects/glasshouse` come from Poly Haven (CC0); the two characters are the supplied Petite models; animation clips are from three.js' Xbot (Mixamo).

Cloth: three-drape, Apache-2.0, © 2026 Serdar Öztürk, derived from NeDO (Apache-2.0). Licence, notice and our changes are in `third_party/three-drape`.

Dancer model and dance clips: `examples/dancer/dancer-model.glb` from [NeDO-Web-Sim](https://github.com/scottstts/NeDO-Web-Sim) (repository licence Apache-2.0, copy in `projects/glasshouse/licenses`). The repository says nothing separate about the model or where the dances come from, so ask its author before you sell a game with it.

## Dancer, dress and shader graphs (2026-12-22)

The dancer's gown comes from **NeDO-Web-Sim** (`examples/dancer/`, Apache-2.0; licences in
`projects/glasshouse/licenses/`): a champagne-ivory silk-satin gown plus a semi-sheer chiffon cape,
shrink-wrapped to her skeleton. The original derives its look procedurally — a 512px canvas
micro-weave height field turned into normal/roughness maps plus a node-graph material
(satin sheen; chiffon fresnel alpha). BlackEngine reproduces that recipe with cooked textures:

- `projects/glasshouse/tools/make_gown.py` generates the satin weave (warp/weft/twill/slub height
  field → normal + roughness) at 1024px with a faint damask motif; cooked to
  `content/tex/gown_satin_{col,nrm,orm}.btex`. The chiffon set is `cape_chiffon_*`.
- She is animated: `models/dancer.bmdl` carries all three original seamless loops
  (`dance_01` 23.2s, `dance_03` 12.8s, `dance_04` 10.8s); `scripts/dance.lua` cycles them.
- **Shader graphs**: a Mesh/Cloth `Shader graph` field names a graph texture (binding 5) whose
  RGB tints the albedo and whose fresnel drives chiffon-style alpha (`mesh.frag`/`graph.frag`,
  `Graph fresnel` ≈ the original's fresnel mix). Author them in the editor's Shader Graph window
  (`.sg.json` files in `content/shaders/`, subgraph presets satin/chiffon/ivory veil/glitter);
  Bake cooks `tex/<name>.btex` + `tex/<name>_orm.btex` with blackcook.

## Editor, VFX, audio and input additions

- Asset panel: real texture previews for `.btex`, triangle/joint/clip counts for `.bmdl`, and
  scroll-wheel item-size zoom (54–200px cells).
- Selection outline: inverted-hull rim (orange) around selected models/meshes, on top of the
  bounds box. `F` focuses the selection. The viewport grid is effectively infinite: it grows with
  camera height and fades with distance.
- Hierarchy icons: Sky uses the sun icon; point lights a bulb; VFX emitters a sparkle.
- **VFX Emitter component** (`C_VFX`): rate/speed/life/size/spread/gravity/colour plus an optional
  JSON graph (`content/fx/*.json`) and periodic bursts; drives the CPU particle pool.
- **Audio**: miniaudio spatialisation (inverse attenuation, per-sound position, listener follows
  the game camera), voice handles with stop/volume, and three mix buses (0 sfx, 1 music, 2 ui)
  via `sound.playAt/handle/set/vol/setVolume/stop/listener` in Lua.
- **Input**: pause action (P/Esc, gamepad Start) joins fire/jump/aim/sprint/restart/interact/
  outfit on keyboard/mouse/gamepad/touch; `input.rumble(l, r)` drives gamepad vibration where the
  platform exposes it.


## Plugins

Black Engine supports runtime plugins: shared libraries in
`<project>/plugins/`, `./plugins/`, or `<engine>/bin/plugins/` implementing
`black_plugin_init(BlackHost*)` (see `src/runtime/plugins.h`). They can add
Lua libraries, inspector components with saved fields, and Tools-menu
actions. A working example ships in `plugins/src/hello.cpp`; the user guide
is in `docs/plugins.md` and a copyable template in `plugins/template/`.

## Scene safety, templates and PCG layouts

Scenes can be created from File > New scene with a template (Blank, Basic, or
Landscape). Saving works manually (Ctrl+S / Save as), on exit (you are prompted
when the scene is dirty), and automatically: every 120 s the editor writes a
non-destructive `<scene>.blevel.autosave` backup (your saved file is never
overwritten by autosave). Opening a scene whose backup is newer offers to
restore it; backups also appear in File > Open level marked "(autosave backup)".

The PCG Building component gained Unreal-PCG-style **Layout** modes: Single
building, Street row (a row of varied buildings facing a road with sidewalks),
and Village ring (buildings around a plaza, fronts facing the centre). Set
Layout, Layout buildings and Layout gap in the inspector; demo levels are
`content/levels/pcgstreet.blevel` and `pcgvillage.blevel`.

## Navmesh and KTX2 textures

**Navmesh (Recast/Detour, vendored in `third_party/recast/`, zlib licence).**
The world bakes a navmesh automatically on load (static triangle soup from all
rendered meshes; agent defaults height 1.7 m, radius 0.38 m, climb 0.5 m) and
caches it next to the level as `<level>.blevel.navmesh`; delete that file to
force a rebake. Editor: **Tools → Bake navmesh**, **Tools → Show navmesh**
(poly outlines). Lua: `nav.bake()`, `nav.ready()`, `nav.clear()`,
`nav.nearest(x,y,z)`, `nav.path(x1,y1,z1, x2,y2,z2)` (list of `{x,y,z}`
waypoints), and crowd agents `nav.agentAdd/agentTarget/agentPos/agentRemove`
with local avoidance and separation (128 agents max).

**KTX2.** Textures may be supplied as standard Khronos KTX2 files instead of
`.btex`: ASTC (all 2D block sizes), BC1–BC7 and uncompressed RGBA8 containers
are read directly (`src/runtime/ktx2.*`); when the GPU lacks ASTC the levels
are transcoded on load (desktop). Name resolution is interchangeable —
`<name>_col.btex` falls back to `<name>_col.ktx2` and vice versa — so existing
materials work unchanged. `blackcook texture` writes `.ktx2` when the output
ends in `.ktx2` (ASTC 6x6, full mip chain). Basis Universal payloads
(`vkFormat == 0`, ETC1S/UASTC) are recognised but not transcoded yet.

**Video.** Cutscenes and animated screens play from cooked `.bvid` files
(PNG/JPEG frame sequences with per-frame delays - no codec library needed):
`blackcook video frames/ out.bvid [fps]`, `blackcook video in.gif out.bvid`
or a single still image. Add a **Video Screen** component to any entity
(scale the entity for screen size; the box's faces show the clip, unlit), set
Source/Loop/Autoplay, and control playback from Lua with
`video.play/pause/stop/seek(entity, t)`, `video.time/duration/playing/frame/frames(entity)`.
Frames decode and upload as they are reached, so keep clips modest
(resolution x frame count). H.264/MP4 transcoding to `.bvid` can be done with
any external tool that exports a PNG sequence or GIF.


**Audio middleware.** The miniaudio layer now has an FMOD/Wwise-style mixing
model (`src/runtime/audio.cpp`): four buses (SFX/UI/Ambience/Music) each with
gain → peaking EQ → Freeverb-style reverb → master limiter, plus per-voice
fades, pan and pitch. From Lua: `sound.define(name, {files}, bus, volJitter,
pitchJitter)` + `sound.post/postAt` for variation events;
`sound.param(name[, v])` with `sound.bindParam(name, "bus"|"verb"|"eq"|"master",
target, inMin, inMax, outMin, outMax)` RTPC mappings; `sound.snapshot(name)` /
`sound.applySnapshot(name, fadeSec)`; `sound.duck(triggerBus, targetBus, dB,
attack, release)` sidechain ducking; `sound.music(name, fadeSec, vol)` /
`sound.musicStop(fadeSec)` crossfading music decks; `sound.verb(bus, wet)`,
`sound.eq(bus, dB, freq)`, `sound.fade(handle, inSec, outSec)`.
Set `BLACK_AUDIO_NULL=1` to run on the null backend for headless testing.

**Ray tracing.** A software BVH ray tracer (`src/runtime/rtrace.*`, the same
tracer that bakes the light-grid GI) now also serves gameplay queries:
`rt.raycast(ox,oy,oz, dx,dy,dz[, maxDist])` returns
`{x,y,z, dist, nx,ny,nz, entity}` or nil, `rt.shadow(...)` any-hit occlusion,
`rt.ao(x,y,z, nx,ny,nz, radius)` hemisphere openness, `rt.build()` /
`rt.triCount()`. The scene rebuilds automatically when entity transforms
change. Reflections sample the baked grid along the reflection ray (offset
ahead of the surface), so glossy/metallic materials pick up bounced scene
radiance; hardware `VK_KHR_ray_tracing_pipeline` acceleration is not used yet
(`rt.hardware()` reports false) - the tracer is CPU software, shared with GI.

**Terrain editor.** Add a **Terrain** component (with a Mesh component) to
an entity for a sculptable heightfield: size, resolution (33-257 verts per
side), seed and height scale in the inspector, plus New seed / Regenerate /
Flatten buttons. Heights are generated from value-noise fbm, stored in the
level file (base64 centimetre int16), and can be sculpted in the viewport
(view menu: **Sculpt terrain** — Raise/Lower/Smooth/Flatten brushes, Shift
inverts raise/lower). The mesh is generated at runtime into the entity's
Mesh (GenMesh), so physics collision, ray tracing, navmesh baking and GI
baked lighting all use the real terrain triangles. Lua: `terrain.height(e,
x, z)` and `terrain.raise(e, x, z, radius, amount)`. The Landscape template
now creates a terrain. See `docs/terrain.md`.

**Animation retargeting.** An Animator can play another skeleton's clips:
set **Retarget clips from** (a `.bmdl` path) in the inspector, or
`anim.retarget(entity, srcModel [, boneMap])` from Lua. Clips are remapped
with the bind-pose delta method (per-bone `dstBind * conj(srcBind) * src`
world rotations, so T-pose/A-pose source rigs land correctly), root
translation is scaled by the hips-height ratio, and unmapped bones inherit
their parent's delta. Bone matching is by normalised name (prefixes like
`mixamorig:` stripped) plus an optional explicit `{srcBone = dstBone}` map.
Retargeted clips are cached per (source, target, map) and work with the
locomotion graph and `anim.play` actions like native clips.

**Save games.** Numbered slots (0-999) in `<save dir>/saves/` hold a full
world snapshot plus a Lua-defined state blob and metadata (name, level,
timestamp, playtime). Lua: `save.write(slot [, name])`, `save.read(slot)`,
`save.exists(slot)`, `save.delete(slot)`, `save.slots()`, `save.meta(slot)`,
and `save.set(key, value)` / `save.get(key [, default])` for serialisable
script state (numbers, strings, booleans, nested tables/arrays). Reading a
slot reloads the world from the snapshot and restores the state before
scripts start, so `save.get` works in `start()`. Slots sync best-effort to
the platform cloud backend. See `docs/savegames.md`.

**FSR-style upscaling.** Render the 3D view at a reduced internal resolution
and upscale to the output size with an edge-directed anisotropic Lanczos
filter plus contrast-adaptive sharpening (EASU/RCAS-style, one pass each,
no temporal history). Presets: off (the previous FXAA + sharpen output
pass), quality (1.5x), balanced (1.7x), performance (2x) and ultra
performance (3x). Lua: `gfx.fsr(mode)` by number or name
(`"off"`, `"quality"`, `"balanced"`, `"performance"`, `"ultra"`),
`gfx.fsrMode()` and `gfx.fsrSharpness([x])`.

**Platform services & crash reporting.** A Steamworks/console-style platform
layer (`plat.*` in Lua) with a persistent local backend by default
(achievements, stats, cloud-save files in the save dir) and an optional real
Steamworks backend that compiles only when you pass
`-DBLACK_STEAMWORKS_SDK=...` (see `docs/platform.md`). Crashes write
symbol-ready text reports (signal, registers, backtrace, level context) to
`<save dir>/crashes/`, keeping the last 20.

## Platforms

Linux, Windows (PE32+) and macOS x86_64 (MoltenVK) desktop builds, plus Android
APK (minSdk 28 / Android 9, targetSdk 37 / Android 17, NDK r30) via
`tools/blackdroid.py`. The macOS cross build now includes the CoreAudio audio
backend: minimal stub headers in `third_party/prebuilt/macos/stubheaders/`
carry the real SDK constant values, and miniaudio dlopens CoreAudio /
AudioToolbox / CoreFoundation at runtime, so no Apple SDK is needed to build.
