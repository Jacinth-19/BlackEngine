# From prototype to finished art — the BlackEngine workflow

Researched from professional indie workflows, then mapped onto what this
engine already has. The short version: a "console-level" look is not more
features, it is **discipline** — fixed lighting keys, a written colour
script, PBR + wear, and restraint in post. This doc is the checklist the
new "Harbour Dusk" adventure scene (`levels/harbour.blevel`) was built
against.

## The four stages

1. **Blockout / greybox.** Basic shapes at real scale, built for the
   gameplay camera first. No textures. The only question is composition,
   silhouettes and sight-lines. Review greyscale: if the scene reads in
   black and white, the values are right.
2. **Whitebox + first lights.** Flat materials, one key light, one sky,
   fog. Fix the five lighting keys (below) now, early — lighting is the
   last stage to finish but the first stage to start roughly.
3. **Polish.** Final models, PBR texture sets (base colour / roughness /
   metalness / normal), wear (dirt in corners, chipped paint, rust,
   scuffs — this is what sells age and history), consistent texel
   density, LODs, naming + scale conventions.
4. **Post, restrained.** Bloom for highlights only, a gentle grade,
   film grain / vignette last. If you need post to rescue the image, the
   lighting is wrong.

## Colour script

One line per beat of the experience: dominant colour, brightness, light
direction. Harbour Dusk's script:

| Beat | Feel | Dominant | Light |
|---|---|---|---|
| Arrival (menu) | calm, golden | warm amber | low sun, camera-left |
| Plaza | lively, readable | neutral stone, saturated accents | sun + sky fill |
| Waterfront | quiet, blue-hour | steel blue | fading sun, lamps |
| Cutscene close-ups | intimate | warm skin tones | key + bounce |

Rule: reserve saturation for props, signage, foliage and interactables;
keep large surfaces (walls, ground) near-neutral so the accents pop.

## The five lighting keys

1. **Sun / key direction** — one strong direction, low for drama.
2. **Sky / ambient** — the fill colour; must agree with the sun's time
   of day. Use an HDRI sky rather than ad-hoc ambient.
3. **Fog** — depth cueing; colour = horizon colour of the sky.
4. **Post** — bloom threshold high (only sun glints + lamps bloom).
5. **Grade** — one gentle LUT/grade; never stacked effects.

## Polishing checklist (used for Harbour Dusk)

- [ ] Greybox reviewed in-engine from the gameplay camera
- [ ] Greyscale readability check
- [ ] Lighting keys fixed before final art
- [ ] PBR sets on hero surfaces (cobble, plaster, wood, metal)
- [ ] Wear passes: dirt gradient at wall bases, rust streaks, scuffed
      stone edges
- [ ] Saturated accents only on interactables
- [ ] Texel density consistent across hero assets
- [ ] LODs / collision proxies on imported meshes
- [ ] Post: bloom threshold high, grade gentle, grain last

## Mapping onto BlackEngine tools

| Technique | BlackEngine equivalent |
|---|---|
| Blockout | PCG builder + primitive meshes, Terrain |
| PBR + wear | Poly Haven texture sets (`tex/`), ORM maps, custom shader graphs |
| Lighting keys | Sun + sky HDRI + fog + bloom + colour grade (renderer quality) |
| Character finish | skin/eye/hair/cloth shader graphs, secondary physics |
| Interactivity polish | decals, VFX graphs, dialogue system |

Harbour Dusk is the worked example: stage 1–2 already existed as the
glasshouse sample; stage 3–4 is what the graph-based materials, decals,
hair/cloth/skin/eye shading and the lighting keys add. See
`content/docs/character_audit.md` for the heroine's rig status.
