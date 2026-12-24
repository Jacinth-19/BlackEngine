# Audit round 3 (Dec 2026) — Sakura catalogue re-check + fully/partial/incomplete reconciliation

Method: channel catalogue re-enumerated today with yt-dlp (`--flat-playlist`
on `@sakurarabbit6708/videos` → **71 videos**; channel total is 183 including
Shorts, which were sampled in the round-2 audit and are mostly duplicates of
the long-form demos). Every technique below is mapped to engine evidence
(code, tests, captures). This supersedes the status claims in earlier
status posts where they conflict.

## Catalogue diff (71 videos → engine status)

| Video(s) | Technique | Status |
|---|---|---|
| `kMnThMNybLo` Stocking Tears, `QAli29nfTPg` Stocking Pulling, `6gQlCBsQu_k` Unity Stocking | Grab/stretch/tear knit | **Implemented** (`cloth.grab/drag/strain`, Stockings fabric, strain-split tears; shoetest) |
| `Zkw83A-Fv7w`, `HOWjHEr3j_w` single drop of water; `Xml20C5nm2k` playable liquid demo | Liquid droplets on cloth (viscosity, tension, trails) | **Implemented** (cloth-graph droplets; shoetest droplet stages). Partial details: trail fade-out is expiry-based, liquid filaments at torn edges not modelled |
| `UocmrQpvmK8` "Another update to the stocking physics!" | Cloth wraps obstacles + pulls straps | **Implemented this round** (WrapPole in `shoe_test`: knit pulled around a rigid-body pole stays wrapped under tension; `cloth.near/bounds` prove surface contact; shoetest wrap checks) |
| `_Dv-Ieg7nj0`, `9AuEEIb2SIs` shoe feature | Foot finds shoe, auto-fit | **Implemented** (`anim.ikFoot` seek/insert + socket equip; shoetest) |
| `yMCip4yJSDg`, `Y_C5bk_E2w8` glitch | Interactive glitch post FX | **Implemented** (`gfx.glitch`) |
| `2fRiMXeIKVE`, `D7YJoUDMb9w` foam | One-click foam (bubbles + wet sheen) | **Implemented** (foam subgraph + cooked texture; no soft-intersection depth fade) |
| Shorts: custom dissolve | Shader dissolve | **Implemented** (`Mesh.Dissolve`) |
| `plNz-EQCwII`, `SiZ2_UiZrlA` toon rain; `bR4wejUvmqk` rainy night; `8xUh8FBBv6A` real-time rain; `vHHUrr_Ny8g` snow | Rain/snow/night weather | **Implemented** as realistic weather (5 states, wetness, streaks, puddles+splash). The *toon* rain style specifically: not implemented |
| `8xFAHuY9-eE` Holo Window | Holographic window FX | Not implemented |
| `9fHNJ2i0HhY` real-time mobile effects; `5sao0uAnM3k` adaptive heel height (URP) | Mobile effects, adaptive heel | Quality/FSR presets implemented; **adaptive heel not implemented** (authored shoe + socket equip instead) |
| `ynZh1Bk2MJs` eyes; `i0AH2uuevfk` eyes drive eyelids; `V8g3lbuU1-c` translucent prosthetic shader; `_uyZwF2QmyE` real-time hand | Eye/skin detail | Eye shading + transmission presets implemented; eyelid motion via ARKit52 face graph; prosthetic-grade translucency and hand detail are **partial** (heroine pass) |
| `sre5-Cq0EG0`, `8b86OFqdO3M` facial wrinkles | Wrinkle detail | **Partial** — face graph/A2F blendshapes exist; dedicated wrinkle normal/AO detail not authored |
| `40Sb3qkYv7k` pressing the skin | Skin pressing/deformation | **Partial** — foot-load deformation only (toe splay/press + hip settle); no general soft-body skin press |
| `h6aYBD04PJo` change clothes; `0H1HE6H8VAo` multiple clothing layers | Wardrobe layering | **Partial** — bone-attached garments exist; no change-clothes/layering system demo |
| `DvQzY2maJl8` ribbon | Ribbon trails | **Partial** — spline system exists; no ribbon-mesh demo |
| `1m1Dux2SclU`, `Jtf7keD6fiA` real-time GI (Unity 6) | Dynamic GI | **Partial** — baked irradiance + runtime GI grid; not full dynamic GI |
| `f82TFJRbfSA` smoke | Smoke | **Partial** — particle bursts + volumetric fog; no volumetric smoke system |
| `OCr1K446lz0` portal | Portal rendering | Not implemented (planar mirror reflection exists; portals do not) |
| `63-4VAMylV8` spatial transformations | Retargeting/transforms | **Implemented** (skeletal retargeting) |
| `vbm2DVnkRWs` hair system | Hair | **Implemented** (verlet `CHair` + spring bones; heroine Kajiya-Kay pass); final fit tuning partial |
| `B3SjoHKdjnA` ball skill effects | VFX particles | **Implemented** generically (particle bursts, sparks presets) |
| Environment/art demos (`6lXGp317egc` Desert2, `NJcnYQeDA1g` wasteland, `PNpXWp10Mw` jungle tomb, `MBcchc9_V30` log cabin, `_SfWRuBQBfA` cave, `BAIVwqYNKMw` alien, `FDXoIKY1_i8` outer space, `9v3MtmoN5Mw` interstellar, `vLGi1-CBzR0` mecha hangar, `BJMAE1bzYlc`/`H7CjGUUiNno` angel fall, boss/cyberpunk/digital-girl set, `dxTsi0Dv4w8`, `_Lh05SXoMaQ` Walk) | Scene/character art | Technique coverage exists (terrain, sky/weather, GI grid, characters); these are art content, not missing systems. Walk/idle/run clip set on `petite_street` verified; fuller clip set and final art pass remain **partial** (biggest visual gap, agreed) |
| `HstdCrnuEEs` Neural Nexus (Convai) | AI-driven NPC world | Dialogue + NPC traits + local/API AI assistant implemented; full crowd/AI-world: **partial** |

## Reconciliation of earlier status claims → current truth

- **Face-graph node editor + Audio2Face-3D import** — *was* "not built"; now
  **implemented** (`anim.faceGraph` runtime, A2F ARKit52 import path, native
  envelope lip-sync `anim.faceAudio`).
- **Local/API engine AI assistant** — *was* "not built"; now **implemented**
  (Lua `ai.lua`, Ollama/LM-Studio + OpenAI-compatible providers, mock-verified
  in CI as `ai-ping`; live keys are user-side).
- **Animation-controller authoring** — **implemented** (controller window,
  `anim.graph` transitions verified).
- **NPC personality traits** — **implemented** (`CNpc` traits + `npc.lua`);
  full GTA-style crowd system still partial (Recast crowd agents ≤128 exist).
- **Heroine hair/cloth/skin shader pass** — **implemented** (Kajiya-Kay hair
  shading, cornea/eye, skin transmission presets); final top fit/art tuning
  remains partial.
- **Mirror / wine glass / tequila / caustics / condensation / spot+area
  lights / weather+time / puddles / sweat / dirt / tattoo / blood** — all
  **implemented in round 2** (parlourtest 14 checks; captures
  `sakura_captures/parlour_*.png`, `harbour_*.png`). Tattoo *placement*
  orientation per bone still needs an editor tuning pass (mechanism verified:
  decals follow bones beside the skin surface).
- **Inno Setup PC export** — *was* "not compiled"; now **compiled**
  (`GlasshouseSetup1.0.exe`, ISCC under Wine in sandbox; see
  `production_readiness.md`). Running it on Windows + signing still pending.
- **Web target** — spike + probes done (`docs/web_build_spike.md`); backend
  port not started. **iOS**: not started.
- **Euphoria-style physics** — Jolt + spring bones + procedural push/lean;
  full muscle layer **partial**. **Motion matching** — runtime verified;
  production demo on hero character **partial**. **Rigging** — blink,
  look-at, 2-bone IK; full constraint stack **partial**.
- **Android device run** — tooling implemented (`blackdroid run`), physical
  device run still pending from this sandbox.
- **Steam backend** — compile-guarded (`BLACK_HAS_STEAMWORKS`), live-client
  run pending. **Real-GPU CI** — still llvmpipe goldens.
- **Binary FBX/USD-C** — ASCII FBX + partial USD only. **KTX2 Basis** —
  recognised, not transcoded (ASTC/BC KTX2 read/write works).
- **Networking hardening** — loopback-verified; auth/encryption/rollback and
  non-loopback testing open.
- **TENKOKU astro** — sky/clouds/weather/moon done; lat-long, year cycle,
  lunar phases, aurora, eclipse, weather audio open.

## Still-open catalogue gaps (priority order)

1. Adaptive heel height (`5sao0uAnM3k`) — small, shoe-system adjacent.
2. Toon rain/shading style; Holo Window.
3. Portal rendering.
4. Real-time GI beyond the grid; volumetric smoke.
5. Facial wrinkle detail; general skin press beyond foot-load.
6. Multi-layer clothing/change-clothes demo; ribbon demo.
7. Liquid filaments + trail fade refinement (Patreon Dec 2026 update details).

Everything else from the catalogue is implemented or covered at the
technique level above. Shorts were not re-enumerated this pass.
