# Getting started with Black Engine (Unity-style tour)

## 1. Open the editor and a scene

Launch `bin/blackeditor` (optionally with a project folder). The
Assets panel lists `content/`; double-click a level to open it:

- `levels/adventure.blevel` — adventure prototype (keys → sealed
  yard → sea chest), start here.
- `levels/harbour.blevel` — Harbour Dusk plaza with NPCs, dialogue,
  quests and the crime/wanted loop.
- `levels/systems.blevel` — every system component on one screen.

Help → **Getting started** reopens this tour inside the editor.

## 2. The editor layout

- **Hierarchy** (left): entities and children; click to select,
  Ctrl+K searches entities, assets and commands.
- **Viewport**: right-mouse + WASD/QE fly, Shift fast, wheel speed;
  F focuses the selection; 1/2/3 move/rotate/scale gizmo.
- **Inspector** (right): transform + components. "What drives it"
  summarises script/animator/cloth/physics drivers. Add components
  from Create (top bar) or the `+` row.
- **Assets**: import models (File → Import a model; glTF/GLB/FBX/
  USD go through `blackcook` to `.bmdl` with LODs + ASTC textures).

Windows dock anywhere (ImGui docking): Script editor, Shader graph,
Animation graph, Dialogue graph, Visual script debugger, Build
profiles — all under Tools.

## 3. Play it like a game

Run `bin/blackplayer projects/glasshouse`. With `mainMenu` on, the
player boots into the main menu: **Play**, scene list, **Settings**
(quality/FSR/shadows/volumes, saved to `<project>/saved/settings.json`),
Quit. In game: WASD move, mouse look, Space jump, Shift sprint,
E interact, mouse fire, Esc back to menu, F3 performance readout.

`bin/blackplayer <project> --level levels/adventure.blevel` jumps
straight into a scene (`--size`, `--mobile`, `--shot file.png`
for captures/tests).

## 4. Scripting (Lua)

Entity scripts are `content/scripts/*.lua` with `start/update/late`
hooks; saving a script in the editor reloads it in the running game.
Key libraries: `ent, char, anim, input, sound, hud, save, game,
net, loc, nav, ai` (see `scripts/systems_test.lua` for a runnable
tour of all 48 API-surface checks).

Input actions are data (`content/inputmap.json`, Tools → Input
actions): `input.down("jump")`, `input.pressed("interact")`,
`input.axis("MoveX")` work the same on keyboard, gamepad, mouse and
touch.

## 5. Project settings, preferences, builds

- **Tools → Project settings**: company/product/version/bundle id,
  icon, default window size/fullscreen, quality preset, boot scene —
  written to `black.project.json`, read by every player build.
- **Tools → Preferences**: editor-only choices (autosave, default
  visibility helpers, asset size), saved in `editor_prefs.json`.
- **Tools → Build profiles**: per-target builds (Desktop/Windows/
  macOS/Android), scenes, defines, inputmap, quality; Apply writes
  the player settings, Build compiles, *Write build script* emits a
  reproducible `.sh`. Android: Build APK / Install and run on phone.
- **Windows installer**: `projects/glasshouse/installer/Glasshouse.iss`
  (+ optional Authenticode signing via a named SignTool) — see
  `installer/README.md`.

### Weather, lights and mirrors (round 2)
- **Lights:** Light component Type = Point / Spot / Area (cone angle, soft edge, area
  width/height), plus the directional sun from the Sky component.
- **Weather:** from Lua `weather.set("rain")` (clear/cloud/rain/storm/snow), `weather.wet()`,
  `weather.hour(h)`. In the harbour demo, keys 1–5 switch weather and T advances time.
  Wet world = darker, glossier surfaces; puddles fill as `wet` rises.
- **Mirror surfaces:** Mesh Shading = Mirror gives a true planar reflection (one per scene).
- **Skin FX:** shadergraph presets `skin_sweat`, `skin_dirt`, `condensation`; tattoos/blood
  are Decal components (optionally bone-attached). Demo: `levels/parlour.blevel`.
- **Cloth liquids:** `cloth.drop(sheet, "water", 8)` beads liquid on a cloth (also `"blood"` /
  `"lotion"`): droplets slide downhill over the knit, merge, shed trails, drip off the hem, and
  fling free when the fabric is strained hard. Query with `cloth.drops(e)` / `cloth.falling(e)` /
  `cloth.dropY(e)`; `cloth.wipe(e)` cleans up. Exercised in `levels/shoe_test.blevel`.

## 6. Tests

`tools/ci.sh` builds and runs the systems test, migration test,
harbour flow test, adventure test, the shoe-fitting / dissolve /
cloth-grab demo test (`levels/shoe_test.blevel`), AI-assistant mock
ping, golden screenshot and loccheck.
Regenerate goldens with `UPDATE_GOLDENS=1 tools/ci.sh`.
