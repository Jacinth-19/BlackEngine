# Terrain editor

A **Terrain** component (`CTerrain`) on an entity that also has a **Mesh**
component turns it into a sculptable heightfield. The mesh is generated at
runtime into the Mesh component's `GenMesh`, so everything that consumes
geometry triangles — physics collision (with a Rigid Body), `rt.raycast`,
navmesh baking, cloth collision and baked GI — uses the real terrain
surface, at full resolution (no triangle cap).

## Component fields (inspector)

| Field | Meaning |
| --- | --- |
| Size | Terrain extent in metres (square), 10–2000. |
| Resolution | Vertices per side: 33 / 65 / 97 / 129 / 193 / 257 (129 = 32k triangles). Changing resolution regenerates heights from the seed. |
| Seed | Noise seed used by **Regenerate**. |
| Height scale | Amplitude (±metres) of the generated noise. |
| Collision | Build a Jolt mesh shape from the surface when the entity has a Rigid Body. |
| Heights | Persisted heightfield: base64 int16 centimetres, row-major. Edited by sculpting/regeneration; treat as opaque data. |

Inspector buttons: **New seed**, **Regenerate** (noise from seed),
**Flatten** (all heights to 0). Generated heights fade to 0 at the borders
so terrain meets surrounding geometry cleanly.

The Mesh component provides the material: texture (`tex/<name>_col` etc.),
tint colour, tiling and roughness apply as usual. Slopes are tinted toward
rock grey by vertex colour, on top of the material. UVs are planar world XZ
scaled 8 repeats across the terrain (times the Mesh tiling).

## Sculpting in the viewport

View menu → **Sculpt terrain**, then drag with the left mouse button on the
selected terrain entity (the gizmo hides while dragging the brush):

- **Brush mode**: Raise, Lower, Smooth or Flatten (to the height where the
  drag started). Hold **Shift** to invert Raise/Lower.
- **Brush size** (metres) and **Brush strength** sliders.

On drag end the heights are encoded into the level data, the collision body
is rebuilt, and the edit is committed to the undo history. The mesh rebuilds
live while dragging.

## Lua API (`terrain.*`)

- `terrain.height(e, wx, wz) -> y` — world-space surface height at a point
  (bilinear sample; the entity's transform is applied).
- `terrain.raise(e, wx, wz, radius, amount) -> bool` — raise (amount > 0)
  or lower the surface around a world point with a smooth falloff, then
  re-encode heights and rebuild the mesh; returns false if the entity has
  no Terrain component.

## Notes and limits

- Heights quantise to centimetres (±327 m range) in the level file.
- Changing Resolution discards sculpted heights (regenerates from seed);
  changing Size or Height scale does not rescale existing heights (Height
  scale only affects regeneration).
- Runtime sculpting via `terrain.raise` does not rebuild an existing
  physics body (shapes are immutable); restart play or toggle the body.
  Editor sculpting rebuilds the body automatically on drag end.
