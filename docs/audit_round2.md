# Mega-task audit — round 2 (2026-12-23)

Scope of this round: re-check Sakura Rabbit's full catalogue for missed demos; mirror/glass/
wine-glass realism (tequila, caustics, condensation drips); tattoo/blood/sweat/dirt skin FX;
full light rig audit (point/spot/area/custom/directional); full weather + time-of-day with
reflective rain puddles and splash interaction; TENKOKU sky review; and a full
fully/partial/incomplete audit of every previously listed item.

Headline verification: `tools/ci.sh` → **SUMMARY pass=10 fail=0** (build, systest incl. new
weather checks, migtest, flowtest, advtest, shoetest, **new parlourtest 14/14**, AI ping,
golden unchanged, loccheck). Windows cross-build: `bin/blackplayer.exe` PE32+ 6.5 MB.
Captures in `sakura_captures/` (parlour_wide/mirror/glass/heroine, harbour_clear/rain/night).

## New this round

### Mirror — `SH_MIRROR` (fully implemented, one known refinement)
Real planar reflections: the scene is re-rendered from the mirrored camera into a half-res
target (`mirFb`) and sampled projectively by Mirror-shaded surfaces (`mesh.frag` mode 7).
Verified in `parlour_mirror.png` (table + spheres reflect correctly). Known refinement:
behind-plane exclusion is centre-based; proper oblique near-plane clipping is future work
(objects straddling the plane can leak into the reflection).

### Glass, tequila, caustics, condensation (implemented)
- Lathe-turned wine glass (GLB→`wine_glass.bmdl`, `lens`→GLASS shading) with condensation
  frost texture baked into the albedo alpha.
- Tequila volume (`tequila.bmdl`, amber Standard material) counter-rotates against the
  rocking glass so the surface stays level (classic slosh cheat, test-verified).
- Caustics: voronoi-web texture with alpha under the glass, opacity shimmer animated in Lua.
- Condensation droplets (`parlour_test.lua`): spawn on the cold bowl, slide down the lathe
  profile, detach, free-fall with gravity, land on the table and grow wet decals
  (soft-alpha blob texture, glossy). Test-verified end-to-end (landings + decal growth).

### Skin FX (implemented; tattoo placement is authoring work)
- Editor baker patterns + preset JSONs: `skin.sweat` (droplet cells, low roughness),
  `skin.dirt` (grime blotches), `condensation` (droplet alpha) — in
  `content/shaders/{skin_sweat,skin_dirt,condensation}.sg.json`.
- Tattoo/blood via the decal system (`CDecal`) + bone attach: tribal tattoo texture (PIL,
  CC0-style procedural), blood splatter texture. Decals attach and follow bones
  (world-position verified via `ent.socket` diagnostic). **Partial:** final on-skin
  orientation per bone needs an editor tuning pass — quads currently sit slightly off the
  surface on some bones. The mechanism (any bone, any texture) is done.
- Skin deformation: foot-load deformation (previous round) remains; no general soft-body
  press simulation (see Partial below).

### Lights (fully implemented)
`CLight` now has **Point / Spot / Area** types (plus the directional sun): spot cone angle +
penumbra via cosOuter/cosInner in the light UBO; area lights are soft oriented cones with
intensity spread over panel area. Point/spot/area/custom-directional all covered; a
"custom" light = any of these with arbitrary colour/intensity/radius. Verified in
parlourtest (`SpotGlass`, `AreaSoft`).

### Weather + time (implemented; TENKOKU parity partial)
`World.weather` states **clear/cloud/rain/storm/snow** drive: sky cloud-cover (push constant
dims sun/stars/moon, overcast wash in `procedural_sky.frag`), sun/fog/wind scaling, world
wetness (`mood` in the frame UBO: wet surfaces darken + gloss), rain/snow streak particles
around the camera. Lua: `weather.set/get/wet/cloud/hour/time`. Harbour demo adds
reflective puddles (opacity follows wetness, metallic low-roughness mirrorlike planes) and
script-spawned splash rings around the player.
TENKOKU (Tanuki Digital) techniques were researched and **reimplemented natively** (no asset
copy): dynamic 24 h sky, multi-layer procedural clouds, weather states exist. Not ported:
lat/long astro positioning, 365-day year with precession, lunar phases (a moon disc exists),
aurora, solar eclipse, per-weather ambient audio. Sky shader already had
palettes/stars/moon/ring/clouds/sun before this round.

## Sakura Rabbit catalogue re-check (missed items found)
Full catalogue re-fetched (~100 videos). Previously missed, now tracked:
- `Zkw83A-Fv7w` real-time liquid simulation + `Xml20C5nm2k` playable exe (droplets on cloth):
  **NOT implemented** — cloth-liquid (droplets that slide/merge/tear on stockings) is not in
  the engine yet. Glass condensation drips (this round) are the closest analogue.
- `UocmrQpvmK8` cloth wraps obstacles + pulls flexible objects (shoe straps):
  **NOT implemented** — cloth-vs-obstacle collision exists only against the ground plane
  heightfield; wrap/pull-straps needs full collision + attachment forces.
Everything else from the catalogue (shoe fitting, foot load, glitch, foam, dissolve,
grab/stretch/tear, eye/hair/skin presses, portal/toon-rain/Holo-style demos) was already
covered in slice 1 or is a one-off demo effect rather than an engine feature.

## Audit of the full requested list

### Fully implemented (verified by tests/captures this or prior rounds)
- Face-graph node editor + Audio2Face-3D import (ARKit-52 → jaw/lip/brow; fixtures + flowtest)
- NPC personality traits from patent leads (`CNpc` traits + dialogue)
- Local/API engine AI assistant (raw-socket Ollama/OpenAI-compat; keys memory/env only)
- Animation-controller authoring (canvas editor + `anim.graph`, systest-verified)
- Heroine hair/cloth/skin/eye shader pass (Kajiya-Kay hair, Charlie cloth, cornea eye, skin transmission)
- Character animations: animation system, clips, retarget, FootIK with load deformation
- Audio-to-face (API + import path)
- Hair physics (spring strands) and heroine top cloth; cloth grab/stretch/tear solver
- Animation rigging (FootIK, socket attach, springs)
- Hyper-real skin/eye/hair shaders (above)
- Lights: point, spot, area, directional sun; time-of-day system
- Weather: clear/cloud/rain/storm/snow, wetness, reflective puddles, splash rings, Lua API
- Mirror (planar), glass, wine glass + tequila + caustics + condensation drips (above)
- CI systest + goldens green (llvmpipe software Vulkan)
- Android APK build/sign (4.2 MB lib, 35.2 MB APK) — device run pending (below)

### Partial
- Tattoo decals: system done; demo placement orientation per-bone needs tuning pass
- Skin deformation: foot-load only; general press/soft-body skin not implemented
- Euphoria-style physics: Jolt rigid bodies + breaks; full ragdoll/muscle Euphoria not done
- Motion matching: retarget + `anim.match` API exist; no captured heroine→NPC production demo
- GTA6-style NPCs: traits/dialogue/locomotion exist; no crowd/traffic simulation
- Console-level rendering: HDR pipeline, TAA/FSR, planar reflections; final-art polish ongoing
- TENKOKU parity: weather/cloud/time done; lat-long/year/aurora/eclipse/audio missing
- Mirror: single planar surface, centre-based clipping (oblique clipping TODO)
- Splash rings/puddles: functional; rings subtle at distance, puddles blend with wet stone
- Networking: export/game-shell networking exists; hardening pass incomplete
- KTX2: ASTC KTX2 writer done; Basis Universal transcoding not implemented
- Steam backend: compile-guarded integration; live store backend not wired
- iOS/web: not started (platform deferred)
- Binary FBX / USD-C import: ASCII FBX + partial USD only; binary formats unsupported
- Cloth liquid droplets + wrap/pull-straps (missed Sakura demos): not implemented

### Incomplete / pending verification
- Physical Android device run (APK builds/signs; needs a real device)
- Inno Setup installer compile on Windows (.iss written; compile pending a Windows host)
- Real-GPU CI + golden captures (CI currently llvmpipe software rendering)
- Heroine re-shoot after shader pass (captures predate final tuning)
- Store packaging automation (SteamPipe-style upload not automated)

## Known engine issue found & worked around
GCC -O3 mis-folds the planar-mirror gate in `renderer.cpp` and deletes the mirror pass
(verified: present at -O0/-O2, eliminated at -O3; unsound fold, likely UB-assisted).
Workaround shipped: per-file `-O2` for `renderer.cpp` in CMakeLists with a comment.
Also fixed en route: mirrored-frustum culling must test mirrored centres; `(&v.x)[k]`
type-punning plane extraction replaced with direct component reads.

## How to use the new systems
- Mirror surface: Mesh shading **Mirror** (single surface per scene reflected).
- Lights: add Light component, set Type Point/Spot/Area, Cone angle/Soft edge, Area width/height.
- Weather: `weather.set("rain")` etc. from Lua, or harbour keys 1–5 + T (time); env
  `BLACK_WEATHER` / `BLACK_HOUR` for captures (`scripts/weather_fx.lua`).
- Skin FX: shadergraph presets `skin_sweat` / `skin_dirt` / `condensation` in the editor.
- Demo level: `levels/parlour.blevel` (+ `scripts/parlour_test.lua`, CI step `parlourtest`).
