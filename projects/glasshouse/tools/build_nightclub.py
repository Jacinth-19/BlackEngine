#!/usr/bin/env python3
"""Build content/levels/nightclub.blevel — Club Mirage, an original neon
nightclub scene. Re-run after editing layout constants:
    python3 tools/build_nightclub.py
Textures: Poly Haven CC0 sets (brick_wall_001, marble_01, dark_wood) cooked to
content/tex/*.btex + pre-existing library. Neon signs: PIL-drawn.
Music: tools/make_club_audio.py (original 128 BPM techno synth loop)."""
import json, os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ents = []
_id = [0]
def E(name, pos=(0,0,0), rot=(0,0,0), scale=(1,1,1), comps=None, parent=0):
    _id[0] += 1
    e = {"id": _id[0], "name": name, "parent": parent, "visible": True, "open": False,
         "pos": list(pos), "rot": list(rot), "scale": list(scale), "components": comps or {}}
    ents.append(e)
    return e["id"]

def mesh(shape="Box", color=(.8,.8,.8), tex=None, rough=1, metal=0, tiling=2, shading="Standard",
         emissive=(0,0,0), glow=0, opacity=1, nstr=1, shadows=True):
    m = {"Shape": shape, "Color": list(color), "Roughness": rough, "Metallic": metal,
         "Tiling (m)": tiling, "Shading": shading, "Normal strength": nstr, "Cast shadows": shadows}
    if tex: m["Texture"] = tex
    if emissive != (0,0,0): m["Emissive"] = list(emissive)
    if glow: m["Glow"] = glow
    if opacity != 1: m["Opacity"] = opacity
    return m

def box(name, pos, size, mat, rot=(0,0,0), parent=0, shadows=None):
    if shadows is not None: mat["Cast shadows"] = shadows
    return E(name, pos, rot, size, {"Mesh": mat}, parent)

def light(name, pos, color, intensity, radius, typ="Point", parent=0, angle=38, pen=.45):
    c = {"Color": list(color), "Type": typ, "Intensity": intensity, "Radius": radius,
         "Only after dark": False, "Bake into light grid": False}
    if typ == "Spot": c["Cone angle (deg)"] = angle; c["Soft edge"] = pen
    return E(name, pos, (0,0,0), (1,1,1), {"Light": c}, parent)

# ---------- shell ----------
box("Floor", (0,-.1,0), (26,.2,20), mesh(color=(.30,.30,.33), tex="concrete_floor_worn_001", rough=.55, metal=.18, tiling=7))
box("Ceiling", (0,6.1,0), (26,.2,20), mesh(color=(.15,.15,.17), tex="box_profile_metal_sheet", rough=.7, metal=.6, tiling=9), shadows=False)
box("BackWall", (0,3,-10.15), (26,6,.3), mesh(color=(.40,.32,.34), tex="brick_wall_001", rough=.95, tiling=6))
box("FrontWall", (0,3,10.15), (26,6,.3), mesh(color=(.24,.23,.26), tex="plastered_wall_04", rough=1, tiling=7))
box("LeftWall", (-13.15,3,0), (.3,6,20), mesh(color=(.34,.28,.30), tex="brick_wall_001", rough=.95, tiling=6))
box("RightWall", (13.15,3,0), (.3,6,20), mesh(color=(.26,.26,.29), tex="concrete_panels", rough=.9, tiling=6))
for i, (cx, cz) in enumerate([(-8.5,-5),(8.5,-5),(-8.5,0),(8.5,0),(-8.5,5),(8.5,5)]):
    box(f"Column{i}", (cx,3,cz), (.7,6,.7), mesh(color=(.3,.3,.33), tex="concrete_panels", rough=.85, tiling=2))
# neon strips along side walls
box("StripL", (-12.9,3.3,0), (.06,.09,17), mesh(shading="Emission", emissive=(.2,.9,1.2), glow=1.5), shadows=False)
box("StripR", (12.9,3.3,0), (.06,.09,17), mesh(shading="Emission", emissive=(1.2,.25,.8), glow=1.5), shadows=False)
# ceiling light-grid panels over the dance floor (static glow)
for ix in range(4):
    for iz in range(3):
        box(f"CeilPanel{ix}_{iz}", (-3.6+ix*2.4, 5.97, -.6+iz*2.6), (.8,.06,.8),
            mesh(shading="Emission", emissive=(.45,.55,.8), glow=.7), shadows=False)
# entrance door glow (front wall)
box("DoorFrame", (0,1.15,9.93), (2.2,2.3,.12), mesh(color=(.05,.05,.06), rough=.9, tiling=1))
box("DoorGlowL", (-1.12,1.15,9.9), (.07,2.3,.07), mesh(shading="Emission", emissive=(.2,1.4,.5), glow=1.2), shadows=False)
box("DoorGlowR", (1.12,1.15,9.9), (.07,2.3,.07), mesh(shading="Emission", emissive=(.2,1.4,.5), glow=1.2), shadows=False)
box("DoorGlowT", (0,2.34,9.9), (2.3,.07,.07), mesh(shading="Emission", emissive=(.2,1.4,.5), glow=1.2), shadows=False)

# ---------- stage + DJ ----------
box("Stage", (0,.25,-7.6), (12,.5,4.6), mesh(color=(.22,.22,.25), tex="metal_plate_02", rough=.6, metal=.5, tiling=4))
box("StageEdgeGlow", (0,.52,-5.28), (12,.05,.05), mesh(shading="Emission", emissive=(1.2,.3,.9), glow=1.6), shadows=False)
for sx, scol in ((-6.4,(1.3,.3,1.0)), (6.4,(.3,.4,1.4))):
    box("StageStrip", (sx,2.6,-9.8), (.09,4.6,.09), mesh(shading="Emission", emissive=scol, glow=2.0), shadows=False)
# hero neon sign on back wall
E("HeroSign", (0,4.15,-9.85), (90,0,0), (8.4,1,2.36), {"Mesh": mesh(shape="Plane", shading="Unlit", tex="neon_main", color=(1.45,1.45,1.45), tiling=0, shadows=False)})
# DJ booth
box("DJBooth", (0,1.08,-6.3), (3.4,1.16,1.0), mesh(color=(.5,.42,.38), tex="dark_wood", rough=.8, tiling=1.6))
box("DJBoothTop", (0,1.7,-6.3), (3.65,.09,1.35), mesh(color=(.55,.55,.58), tex="marble_01", rough=.3, tiling=1.2))
E("DJSign", (0,1.12,-5.78), (90,0,0), (2.9,1,.97), {"Mesh": mesh(shape="Plane", shading="Unlit", tex="neon_dj", color=(1.15,1.15,1.15), tiling=0, shadows=False)})
tt = []
for nm, tx in (("TT_L",-.85), ("TT_R",.85)):
    tt.append(E(nm, (tx,1.79,-6.35), (0,0,0), (.62,.05,.62),
                {"Mesh": mesh(shape="Cylinder", color=(.08,.08,.09), rough=.4, metal=.4, tiling=1, shadows=False)}))
    E(nm+"Label", (tx,1.83,-6.35), (0,0,0), (.2,.015,.2),
      {"Mesh": mesh(shape="Cylinder", color=(.9,.7,.2), shading="Emission", emissive=(.9,.6,.15), shadows=False)}, parent=tt[-1])
box("Mixer", (0,1.8,-6.5), (.8,.1,.5), mesh(color=(.12,.12,.14), rough=.5, metal=.3, tiling=1), shadows=False)
# DJ (skinned dancer, arms-up routine)
E("DJ", (0,1.45,-6.95), (0,180,0), (1.15,1.15,1.15), {
    "Model Instance": {"Path": "models/dancer.bmdl", "Tint": [1,1,1], "Cast shadows": True},
    "Animator": {"Always update": True, "Graph": "anim/dancer.json", "Speed": 1.0}})

box("DJRiser", (0,.95,-6.95), (1.3,.9,1.3), mesh(color=(.16,.15,.18), rough=.9), shadows=False)
light("DJBack", (0,3.6,-7.7), (1,.85,.6), 22, 7)

# ---------- dance floor ----------
box("FloorPanel", (0,.015,2), (8.6,.03,6.6), mesh(color=(.07,.07,.09), rough=.5, metal=.3, tiling=3), shadows=False)
for ix in range(8):
    for iz in range(6):
        E(f"Tile{ix}_{iz}", (-3.5+ix, .055, -.5+iz), (0,0,0), (.92,.05,.92),
          {"Mesh": mesh(shape="Box", shading="Emission", emissive=(.1,.15,.5), shadows=False)})
# crowd (GPU VAT) + hero dancers
E("Crowd", (0,.08,2), (0,0,0), (1,1,1), {"VAT Crowd": {"Model": "models/dancer.bmdl", "Clip": "dance_03",
    "Count": 42, "Radius": 3.3, "Speed": .95, "Scale jitter": .1, "Bake FPS": 20, "Seed": 7, "Tint": [1,1,1], "Cast shadows": True}})
for nm, p, ry in (("HeroDancer1", (-3.4,.08,-1.4), 150), ("HeroDancer2", (3.3,.08,.8), 200), ("HeroDancer3", (-1.8,.08,4.2), 20)):
    E(nm, p, (0,ry,0), (1,1,1), {
        "Model Instance": {"Path": "models/dancer.bmdl", "Tint": [1,1,1], "Cast shadows": True},
        "Animator": {"Always update": True, "Graph": "anim/dancer.json", "Speed": 1.0}})

# ---------- bar (right wall) ----------
box("BarFront", (11.3,.55,1), (1.1,1.1,7.2), mesh(color=(.45,.36,.3), tex="dark_wood", rough=.75, tiling=2))
box("BarTop", (11.25,1.14,1), (1.45,.08,7.6), mesh(color=(.6,.6,.63), tex="marble_01", rough=.25, tiling=2))
box("BarShelfUnit", (12.72,1.6,1), (.45,3.2,7.2), mesh(color=(.2,.16,.13), tex="dark_wood", rough=.85, tiling=2.4))
bcols = [(.15,.5,.25), (.55,.3,.08), (.6,.65,.7), (.4,.1,.3), (.1,.3,.45)]
bi = 0
for row, sy in enumerate((1.15, 1.95, 2.75)):
    box(f"Shelf{row}", (12.45, sy-.19, 1), (.5,.05,7.0), mesh(color=(.3,.24,.18), tex="dark_wood", rough=.8, tiling=2), shadows=False)
    for k in range(9):
        c = bcols[(bi + k) % len(bcols)]
        E(f"Bottle{bi}", (12.45, sy, -2.1 + k*.78), (0,0,0), (.1,.36,.1),
          {"Mesh": mesh(shape="Cylinder", color=c, rough=.15, metal=.1, shading="Glass", tiling=1, shadows=False)})
        bi += 1
for k in range(5):
    sz = -1.8 + k*1.5
    E(f"Stool{k}", (10.45,0,sz), (0,0,0), (1,1,1), {})
    E(f"StoolSeat{k}", (10.45,.8,sz), (0,0,0), (.42,.07,.42),
      {"Mesh": mesh(shape="Cylinder", color=(.5,.16,.18), rough=.6, tiling=1)}, parent=ents[-1]["id"])
    E(f"StoolPole{k}", (10.45,.4,sz), (0,0,0), (.06,.78,.06),
      {"Mesh": mesh(shape="Cylinder", color=(.5,.5,.52), rough=.35, metal=.8, tiling=1)}, parent=ents[-2]["id"] if False else _id[0]-1)
E("BarSign", (12.92,3.6,1), (90,-90,0), (2.6,1,1.3), {"Mesh": mesh(shape="Plane", shading="Unlit", tex="neon_bar", color=(1.25,1.25,1.25), tiling=0, shadows=False)})
E("Bartender", (12.1,.85,1.8), (0,-90,0), (1,1,1), {
    "Model Instance": {"Path": "models/dancer.bmdl", "Tint": [.92,.9,.95], "Cast shadows": True},
    "Animator": {"Always update": True, "Graph": "anim/dancer.json", "Speed": .45}})
light("BarGlow", (11.6,2.6,1), (1,.75,.45), 14, 7)
# glassware on bar top
for k, gz in enumerate((-1.5, -.2, 1.4, 2.8)):
    E(f"Glassware{k}", (11.3,1.3,gz), (0,0,0), (1,1,1), {"Model Instance": {"Path": "models/wine_glass.bmdl", "Tint": [1,1,1], "Cast shadows": False}})

# ---------- lounge (left) ----------
def sofa(name, cx, cz, ry):
    g = E(name, (cx,0,cz), (0,ry,0), (1,1,1), {})
    M = mesh(color=(.30,.26,.40), tex="cloth_silk", rough=.95, tiling=1.2)
    box(name+"Seat", (0,.34,.1), (2.5,.5,1.0), M, parent=g)
    box(name+"Back", (0,.78,-.42), (2.5,.65,.24), M, parent=g)
    box(name+"ArmL", (-1.14,.62,.05), (.24,.7,.95), M, parent=g)
    box(name+"ArmR", (1.14,.62,.05), (.24,.7,.95), M, parent=g)
    return g
sofa("Sofa1", -10.6, -1.2, 90)
sofa("Sofa2", -10.6, 2.6, 90)
for k, (tx, tz) in enumerate(((-9.7,-1.2), (-9.7,2.6))):
    box(f"LoungeTable{k}", (tx,.42,tz), (1.1,.07,.6), mesh(color=(.45,.45,.48), tex="marble_01", rough=.3, tiling=1), shadows=False)
    box(f"LoungeTableLeg{k}", (tx,.2,tz), (.12,.4,.12), mesh(color=(.2,.2,.22), rough=.5, metal=.6, tiling=1), shadows=False)
    E(f"Tequila{k}", (tx+.2,.55,tz+.1), (0,0,0), (1,1,1), {"Model Instance": {"Path": "models/tequila.bmdl", "Tint": [1,1,1], "Cast shadows": False}})
    light(f"LoungeLamp{k}", (tx-.4,1.1,tz), (1,.7,.4), 9, 5.5)
    E(f"LampShade{k}", (tx-.4,.95,tz), (0,0,0), (.3,.28,.3),
      {"Mesh": mesh(shape="Cone", color=(.8,.6,.35), shading="Emission", emissive=(.9,.6,.3), shadows=False)})
E("Planter", (-11.9,.0,-4.6), (0,20,0), (1,1,1), {"Model Instance": {"Path": "models/planter_box_01.bmdl", "Tint": [1,1,1], "Cast shadows": True}})
E("PottedPlant", (-11.9,.0,5.4), (0,70,0), (1,1,1), {"Model Instance": {"Path": "models/potted_plant_04.bmdl", "Tint": [1,1,1], "Cast shadows": True}})

# ---------- truss + moving spots + beams ----------
for k, tz in enumerate((-4, .5, 4)):
    box(f"Truss{k}", (0,5.35,tz), (17,.32,.32), mesh(color=(.16,.16,.18), tex="box_profile_metal_sheet", rough=.6, metal=.7, tiling=3), shadows=False)
rigs = []
for i, rx in enumerate((-4.5,-1.5,1.5,4.5)):
    rid = E(f"Rig{i+1}", (rx,5.15,.5), (52,0,0), (1,1,1), {})
    E(f"Rig{i+1}Head", (0,0,0), (0,0,0), (.34,.4,.34),
      {"Mesh": mesh(shape="Box", color=(.1,.1,.12), rough=.5, metal=.5, tiling=1, shadows=False)}, parent=rid)
    lid = E(f"Rig{i+1}Light", (0,-.25,0), (0,0,0), (1,1,1),
            {"Light": {"Color": [1,.3,.8], "Type": "Spot", "Intensity": 20, "Radius": 14,
                       "Cone angle (deg)": 36, "Soft edge": .5, "Only after dark": False, "Bake into light grid": False}}, parent=rid)
    E(f"Rig{i+1}Beam", (0,0,2.1), (-90,0,0), (1.15,4.2,1.15),
      {"Mesh": mesh(shape="Cone", shading="Unlit", color=(1,.3,.8), opacity=.04, shadows=False)}, parent=rid)
    rigs.append(rid)
for i, (sx, scol) in enumerate(((-7.5,(.3,.5,1.2)), (7.5,(1.2,.35,.9)))):
    light(f"StageWash{i}", (sx,4.9,-4.2), scol, 16, 15)
light("BoothSpot", (0,3.1,-3.8), (1,.8,.55), 26, 10)

# ---------- mirror ball ----------
E("MirrorBallRod", (0,5.5,2), (0,0,0), (.04,1.6,.04), {"Mesh": mesh(shape="Cylinder", color=(.2,.2,.22), rough=.5, metal=.6, tiling=1, shadows=False)})
E("MirrorBall", (0,4.55,2), (0,0,0), (.95,.95,.95), {"Mesh": mesh(shape="Sphere", color=(.85,.87,.92), rough=.12, metal=1.0, tiling=1, shadows=False)})

# ---------- atmosphere: lights, sky, fx ----------
light("Strobe", (0,5.2,2), (1,1,1), 0, 22)
light("AmbientFillL", (-9,4.2,1), (.5,.35,.8), 13, 13)
light("AmbientFillR", (9,4.2,1), (.8,.4,.5), 7, 13)
light("LoungeGlow", (-10.5,2.6,0.7), (1,.75,.5), 12, 8)
light("DanceWash", (0,4.2,3.5), (.6,.5,1), 22, 12)
light("FloorGlowL", (-3.4,1.6,4.6), (1,.3,.8), 14, 9)
light("FloorGlowR", (3.4,1.6,4.6), (.25,.7,1), 14, 9)
E("Sky", (0,3,0), (0,0,0), (1,1,1), {"Sky and sun": {"Time of day": 23.6, "Sun yaw": 0, "Day length (s)": 0,
    "Sun strength": .04, "Ambient": .5, "Volumetric fog": .5, "Cloud cover": 0, "Ambient occlusion": .9,
    "Reflections": .9, "Bloom": 1.15, "Saturation": 1.14, "Contrast": 1.08, "Exposure": 1.05, "Auto exposure": 0,
    "Film grain": .25, "Outline width": 0, "Wind (m/s)": 1.2, "Gusts": 0}})
E("GlitterFall", (0,4.9,2), (0,0,0), (7.5,1,5.5), {"VFX Emitter": {"Graph": "fx/club_glitter.json"}})
for i, cx in enumerate((-5.5, 5.5)):
    E(f"Confetti{i}", (cx,.7,-5.2), (0,0,0), (1,1,1), {"VFX Emitter": {"Graph": "fx/club_confetti.json"}})
# HazeGlow removed: additive haze stack blew out to a white dome; Sky volumetric fog + beams carry atmosphere

# ---------- people: player ----------
pid = E("Player", (0,.3,8.6), (0,180,0), (1,1,1),
        {"Character": {}, "Script": {"Path": "scripts/nightclub_player.lua"}})
E("Body", (0,0,0), (0,0,0), (1,1,1), {
    "Model Instance": {"Path": "models/petite_casual.bmdl", "Tint": [1,1,1], "Cast shadows": True},
    "Animator": {"Always update": True, "Graph": "anim/harbour.json", "Speed": 1.0},
    "Foot IK": {}}, parent=pid)
E("Eyes", (0,2.2,12), (0,0,0), (1,1,1), {"Camera": {"Field of view": 58, "Near": .08, "Far": 120}})
E("ClubDirector", (0,3,0), (0,0,0), (1,1,1), {"Script": {"Path": "scripts/nightclub.lua"}})

out = {"version": 1, "entities": ents}
with open(os.path.join(ROOT, "content/levels/nightclub.blevel"), "w") as f:
    json.dump(out, f, indent=1)
print("wrote nightclub.blevel:", len(ents), "entities")
