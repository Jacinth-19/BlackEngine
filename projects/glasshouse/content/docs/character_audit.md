# Character capability audit — petite_street / dancer rigs

Binary-level audit of the two heroine rigs shipped in
`content/models/*.bmdl` (read directly from the .bmdl headers, skeleton
and clip tables).

## petite_street.bmdl — 52 joints, 7 clips

**Clips:** `idle` (2.5 s), `walk` (0.97 s), `run` (0.7 s), `agree`
(1.83 s), `headShake` (2.57 s), `sad_pose` (0.07 s), `sneak_pose`
(0.07 s).

**Skeleton highlights:** full fingers (`HandThumb/Index/Middle/Ring/
Pinky 1–3`), toes, `Neck`, `Head`. Root joint `Hips`.

**Missing — and how BlackEngine covers it now:**

| Missing capability | Cover |
|---|---|
| Jump / fall / crouch / turn clips | Procedural pose layer in `World::animate()` (lean, crouch offset, airborne pose) blended over locomotion |
| Jaw / lip / brow / tongue bones | **No bones exist.** Lip-sync is shader-driven: a viseme uniform morphs the mouth region in the skin shader + jaw rotation on `Head`; blink is a shader eyelid fold. Audio2Face-style solver writes viseme weights, not bones. |
| Eye bones | Eye shader does gaze (iris offset by look direction) + blink fold in-shader |
| Hair bones | Hair cards + GPU-ish CPU strand sim on head-bone attachment (secondary physics); scalp mesh is skinned |
| Hand contact poses (wall touch) | Two-bone IK hand/environment rigging (`anim.ikHand`) |
| Expression clips | `agree`/`headShake` + procedural brow/mouth via skin shader uniforms |

**Verdict:** the rig is a locomotion-grade body (fingers/toes/neck/head)
with no facial rig. Everything facial is procedural/shader by design —
that is the modern approach too (Audio2Face-3D solves to blendshapes;
we solve to shader uniforms + head/jaw approximations).

## dancer.bmdl — 65 joints, 3 clips

**Clips:** `dance_03` (12.8 s), `dance_01` (23.2 s), `dance_04`
(10.8 s). Richer spine/head chain (`HeadTop_End`), full finger chains
to index 4. No locomotion — retarget petite's clips onto her with
`anim.retarget(...)` when she needs to walk (verified: 52/65 bones map).

**Gown:** satin shader graph (`content/shaders/satin.sg.json`) + the
chiffon overlay. Cloth-sim on the gown is optional — in this scene the
dress is a tight fitted mesh; cloth physics is applied to her *top*
overlay only where the fitted top needs secondary motion.

## Recommendations implemented in this batch

1. Eye blink + neck/head procedural rotation (look-at, idle sway) —
   always-on layer, Lua-controllable.
2. Audio→face: dialogue graph drives viseme weights into the skin
   shader; characters without mouth bones still read as speaking
   through jaw/head micro-motion + mouth-region shading.
3. Hand/environment IK for wall contact ("graceful contact" like
   Uncharted's ledge/corner touches).
4. Spring secondary physics (hair strands, cloth top, skirt hem) on
   top of Jolt rigid dynamics — Euphoria-flavoured, not Euphoria.
