# Mega-batch research — from prototype to finished game

Research notes behind the character / NPC / art / build-system batches.
This is the "research instead of just adding features" document: what
professional teams actually do, what BlackEngine already has, and what
to build next (in order). Patents and talks are cited as design
evidence, not as proof of any one shipped game.

## 1. Why finished games look "console level" with the same tech

A console look is mostly **discipline**, not more features:

1. **Blockout first** — real-scale greybox judged from the gameplay
   camera; values must read in greyscale.
2. **Lighting keys early** — one sun/key direction, one sky, fog =
   horizon colour, high bloom threshold, one gentle grade. Lighting
   is the last stage to finish but the first to start.
3. **Polish pass** — final PBR sets (base/rough/metal/normal + ORM),
   consistent texel density, baked wear (dirt at wall bases, rust
   streaks, scuffed edges), LODs + collision proxies, decals for
   history (posters, grime, signage).
4. **Restrained post** — bloom only on highlights, grain/vignette
   last. If post has to rescue the image, the lighting is wrong.

BlackEngine already implements this checklist
(`projects/glasshouse/content/docs/art_pipeline.md`); Harbour Dusk is
the worked example. New work should feed stage 3 (wear/decals/
materials) rather than add more post effects.

## 2. Character animation coverage (audit)

From `content/docs/character_audit.md`, read from the .bmdl headers:

- **petite_street**: 52 joints (full fingers/toes, Neck, Head), clips
  `idle, walk, run, agree, headShake, sad_pose, sneak_pose`. No
  jaw/lip/brow/tongue bones, no eye bones, no hair bones — facial
  motion is shader/uniform driven by design. Jump/fall/crouch/turn
  are covered by the procedural pose layer in `World::animate()`.
- **dancer**: 65 joints, dance clips only; petite locomotion retargets
  onto her (52/65 bones map).

**Still needed for a full game** (content, not code): directed turns,
strafe walk/run, crouch walk, jump take-off/fall/land, climb/vault/
mantle, push/pull/squeeze, door/envelope interactions, sit/stand,
vehicle enter/exit, swim, hit reactions, carrying. Each clip needs
root-motion + foot-contact review and phase events; the engine side
(Animator/motion matching, below) is ready to consume them.

## 3. Audio/text → face (Audio2Face route)

NVIDIA Audio2Face-3D (open-sourced SDK + models) generates facial
animation from speech audio: input is mono 16 kHz PCM plus an emotion
track; output is a time-synced stream of **52 blendshape weights**
(68 with optional tongue) at 30 inferences/second. It does **not**
animate head pose or eye look-direction — those remain the host
character system's job. Inference runs on-device (ONNX/TensorRT SDK)
or as a gRPC microservice; Unreal ships a Blueprint-node plugin.

BlackEngine route (chosen: native runtime **and** import):

- **Native now**: dialogue text → phoneme/viseme schedule, or the
  existing wav-amplitude envelope (`anim.faceAudio`) → jaw/lip/head
  micro-motion + blink + emotion presets. Characters without mouth
  bones read as speaking via shader viseme morphs + head/jaw motion.
- **Import next**: a `*.face.json` cache — `{fps, tracks:{viseme|blendshape},
  emotion:[{t, weights}]}` — produced offline by Audio2Face-3D (or any
  solver) and played by the same face solver. No NVIDIA runtime is
  linked into the engine.
- **Node graph** (dialogue graph node):
  `Text → Voice (wav/TTS) → Phonemes → Visemes/Blendshapes → Face rig`,
  with side inputs for emotion track, look-at target, blink and
  head/neck aim. The existing dialogue graph already carries
  speaker/text/voice/emotion/next/effects; the face track is the
  missing payload on the voice node.

## 4. Euphoria-style procedural animation on Jolt

Euphoria (NaturalMotion) is not "ragdoll physics on bones": it is
procedural animation driven by a physics simulation with AI — an
**active ragdoll** whose muscle-like PD motors keep balance, recover
from trips, grab ledges and play reactions without canned clips.

BlackEngine has the ingredients (Jolt rigid bodies, verlet spring
bones, cloth, character controller) but not the active ragdoll.
Roadmap component `Active Ragdoll`:

- one Jolt body per major limb segment, connected by motorised
  constraints; PD "muscles" track the animated pose targets;
- balance/recovery behaviour (feet stepping, arm windmill, get-up)
  as a small state machine over the physics pose;
- blend weight animation ↔ physics (0 = canned, 1 = full physics),
  used for impacts, trips and falls;
- secondary springs (existing `CSprings`) stay as the cheap layer for
  hair/skirt/accessories and soft-tissue sway on spine/head.

## 5. Animation rigging (Unity-style constraints)

Unity's Animation Rigging package runs constraints after the Animator:
Two-Bone IK, Multi-Aim, Multi-Parent/Position/Rotation, Chain IK,
Twist Chain/Correction, Damped Transform, Override Transform.
BlackEngine already has foot IK (`CFootIK`) and Lua hand IK
(`anim.ikHand`) — used in `harbour_player.lua` for Uncharted-style
wall contact: the right hand slides along a wall ahead-right, and
the squeeze-through pattern is animation scrub + hand IK resting on
the wall + additive breathing while stopped.

Roadmap: a `Rig` component holding named constraints (two-bone IK,
multi-aim for head/spine, parent/position constraints for grips),
evaluated after `animate()`, authored in the Animator graph window.
Wall/ledge contact becomes a reusable "contact rig" driven by a
raycast + surface normal, with weight faded by distance.

## 6. Hair shading + physics

Real-time hair (Scheuermann 2004; Marschner et al. 2003): cards/patches
with a flow tangent; Kajiya–Kay anisotropic specular plus a second,
Marschner-style lobe shifted toward the root and tinted by pigment;
wrapped diffuse; per-vertex AO; 3-pass rendering (opaque depth prime,
back faces, front faces) instead of per-frame sorting.

BlackEngine: `CHair` verlet strands (CPU, distance-scaled) +
`hair_dark.sg.json`. Production recipe for the shader graph:

- tangent from flow map (or UV V axis), two shifted Kajiya–Kay lobes
  (primary sharp/white toward tip, secondary softer/pigmented toward
  root), rough wrap diffuse, fresnel rim, vertex AO;
- physics LOD: full strands < 5 m, spring chains mid, skinned cards
  far; collide with head capsule + shoulders; wind from `CSky`.

## 7. Cloth, shoes, skin, eyes — material recipes

**Cloth physics**: full simulation only where cloth is loose;
fitted garments stay skinned (games that remove jackets bake cloth
sims to blendshapes offline — unpredictable in real time).
For the heroine: simulate the dancer's top overlay + skirt hem and
any scarf/cape; keep the tight dress/bottom skinned. Fabric params
already exist (`FABRICS`: Cotton, Silk, Denim, Leather, Nylon, Wool)
plus shader graphs `cloth_cotton/silk/wool`, `satin`, `chiffon`.

| Garment | Sim params | Shader |
|---|---|---|
| Satin gown | low stretch, medium bend | satin (anisotropic sheen) |
| Chiffon overlay | very light, high drag | chiffon (translucent fresnel) |
| Cotton top | medium friction/damping | cloth_cotton |
| Wool knit | high friction, soft | cloth_wool |
| Denim | stiff, strong bend resist | denim preset (todo) |
| Leather | heavy, low stretch | shoe_leather recipe |

**Shoes**: heel = smooth leather (low rough, clearcoat-ish fresnel);
sneaker = matte rubber sole + mesh upper (rough, sheen); boot =
matte leather. Graphs exist: `shoe_heel`, `shoe_leather`,
`shoe_sneaker`.

**Skin**: wrapped diffuse + roughness variation + slight fresnel
sheen (subsurface approximation, no thickness pass on mobile);
`skin_soft.sg.json`. **Eyes**: `eye_amber.sg.json` — iris offset by
look direction, blink fold in shader, wet fresnel highlight.

## 8. GTA-style NPCs — patents and design

Take-Two/Rockstar patents often linked to GTA are public design
evidence (they name no game, and prove nothing about what ships):

- **US11071916 / US11684855 — virtual navigation**: build a coarse
  graph from low-level road/nav nodes; pathfind far journeys on the
  coarse graph, loading detail locally. Road links carry density,
  one-way/highway flags, vehicle-class suitability, surface/weather;
  each driver has traits (acceleration, braking, top speed, cornering,
  skill, vehicle size) that change the route.
- **US11620781 — virtual character locomotion**: small,
  data-driven "motion animation blocks" + archetypes, defined in meta
  files, recombined for conditions (rain, tiredness, injury) instead
  of one clip per state.

BlackEngine design ("personality, not dumb"):

- **Navigation**: Recast/Detour agents (have) + a coarse link graph
  over navmesh portals/districts with per-link density that updates
  from nearby agents; long trips plan on the coarse graph.
- **Perception**: sight cone + LOS, hearing events, personal-space.
- **Memory**: witnessed events with decay, relationship scores
  (kindness/courage/temper already in `CNpc`), reports/confront/flee
  choices (have, in `npc.lua`).
- **Needs & schedules**: home/work/leisure anchors, energy/social
  needs, time-of-day routines; utility scoring picks goals, behaviour
  trees (`ai.lua`) execute them.
- **Crowd LOD**: full brain near, ticked mid-range, dormant far
  (have); animation archetypes = additive modifiers (limp, hurry,
  cold) over shared clip blocks.

## 9. Aura-style engine AI ("our own Aura")

The reference product is **Aura** (tryaura.dev) for Unity/Unreal:
editor-embedded agents with Plan/Ask/Agent modes, project-aware
tools (scene edits, Blueprints/code, builds, tests, screenshots),
MCP/custom tools, and self-verification loops (build → run → test →
iterate).

BlackEngine equivalent (local-first, chosen):

- provider abstraction: Ollama / LM Studio / any OpenAI-compatible
  endpoint; keys come from editor prefs or env vars, never the repo;
- tool registry with confirmation gates: inspect scene, create/set
  entities and properties, bake navmesh, run `tools/ci.sh`, capture
  screenshot, open assets;
- plan files under the project (`plans/*.md`), audit log in Console;
- modes: Ask (read-only), Plan (propose), Agent (execute approved
  tool calls only).

## 10. Input, build system, project settings

- **Input**: named actions already data-driven (`inputmap.json`,
  keyboard primary key + legacy bits for mouse/gamepad/touch;
  `input.down/pressed/axis` in Lua; touch pad on mobile). Roadmap:
  gamepad axes/buttons as named actions, touch gestures, device
  hotplug events, full rebinding UI.
- **Unity-like structure**: *Player Settings* (company/product/
  version/bundle id/icon/default window/quality/defines/inputmap/
  scenes → `black.project.json`) vs *Editor Preferences* (autosave,
  layout, asset browser — editor-only) vs *Build Profiles* (target
  builds). This batch implements the first two as editor windows.
- **Android**: `blackdroid.py` setup/build/package/run (detect +
  install on device) already exists; live script reload exists in
  the editor (save → running game restarts the script).

## 11. Batch plan

1. **This batch**: adventure prototype scene (CC0), game menu
   settings page, Project Settings + Preferences + Tutorial windows,
   Inno Setup Windows installer, research docs.
2. Face track schema + dialogue-graph face node; Audio2Face cache
   import player.
3. Animator Controller v2 (states/blend trees/transitions/layers)
   in the animation graph window; clip-coverage pass for the heroine.
4. Rig component (two-bone IK, multi-aim, contact rigs); hair
   Marschner/Kajiya graph preset + strand LODs.
5. NPC brain v2 (perception/memory/needs/schedules/coarse graph);
   active-ragdoll prototype on Jolt for falls/recovery.
6. Engine AI assistant window (local-first providers + gated tools).
7. Remaining platform work: binary FBX/USDC transcoding, KTX2 Basis
   transcode, net hardening, iOS/web spikes, hosted real-GPU CI.

## 12. Sakura Rabbit (@sakurarabbit6708) — catalogue research + Black Engine mapping (Dec 2026)

Channel audited in full (~70 recent demos + Patreon/FANBOX notes; linked video `_Dv-Ieg7nj0`:
"Just leave a shoe nearby, and the foot will find it and put it on by itself"). Techniques observed:
interactive stocking stretch/tear/liquid simulation (flagship, Nov–Dec 2026 posts), automatic shoe
fitting, foot load deformation (toe spread / arch flatten / heel-ball compression), adaptive heel
height (mobile URP), interactive glitch post FX (HDRP), one-click foam generator (bubbles +
displacement + wet sheen + soft intersections), custom dissolve, toon rain, Holo Window, ribbon,
facial wrinkles, skin pressing, eye-driven eyelids, water-drop simulation.

| Sakura technique | Black Engine equivalent (this slice) | Status |
|---|---|---|
| Foot finds nearby shoe, puts it on | `anim.ikFoot` scripted plant targets + shoe equips to foot socket (`shoe_fit_test.lua`) | Implemented (demo + CI E2E) |
| Foot load deformation | `CFootIK` load → ToeBase splay/press + hip settle | Implemented (skeletal approx.) |
| Adaptive heel height | Authored shoe + socket equip; no auto re-rig | Not implemented |
| Stocking grab/drag/stretch/tear | `cloth.grab/drag/letgo/strain` + Stockings fabric + strain-split tear | Implemented |
| Stocking liquid (droplets, viscosity, trails) | Cloth-graph droplets (`cloth.drop/drops/falling/dropY/wipe`): downhill tension/viscosity slide, merges, trails, hem drips, strain fling + splash | Implemented (shoe_fit_test droplets stages) |
| Interactive glitch | `gfx.glitch(n)` / `BLACK_GLITCH`, slice tears + RGB shift + static | Implemented |
| One-click foam | `foam` subgraph preset + `tex/foam.btex` (bubble cells, wet sheen) | Implemented (no soft-intersection depth blend) |
| Custom dissolve | `Mesh.Dissolve` on graph-alpha noise + hot edge | Implemented |
| Toon rain / Holo Window / ribbon / wrinkles | Realistic rain/snow weather exists (round 2); spline system exists | Toon style + Holo Window not implemented; wrinkles/ribbon partial |
| Cloth wrap around obstacles / pull straps (`UocmrQpvmK8`) | Sheet collides with rigid-body pole; grab+pull corner wraps it under tension (`cloth.near/bounds` verify contact) | Implemented (shoe_fit_test wrap stages) |
| Portal (`OCr1K446lz0`), real-time GI (`1m1Dux2SclU`), smoke (`f82TFJRbfSA`), multi-layer clothing (`0H1HE6H8VAo`), adaptive heel (`5sao0uAnM3k`) | Planar mirror; GI grid; particle fog; bone-attached garments; socket shoe equip | Partial / not implemented — see `docs/audit_round3.md` (full 71-video re-check, Dec 2026) |

Sources: NVIDIA Audio2Face-3D SDK/docs (developer.nvidia.com,
archive.docs.nvidia.com/ace), Scheuermann 2004 + Marschner et al.
2003, Google Patents US11071916/US11620781/US11684855, Unity
Animation Rigging manual, Aura docs (tryaura.dev), Poly Haven API
(polyhaven.com/our-api), Inno Setup help (jrsoftware.org).
