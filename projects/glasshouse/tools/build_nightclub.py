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
def sofa(name, cx, cz, ry, y=0):
    g = E(name, (cx,y,cz), (0,ry,0), (1,1,1), {})
    M = mesh(color=(.42,.30,.30), tex="fabric_leather_02", rough=.85, tiling=1.6)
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
    "Sun strength": .04, "Ambient": .5, "Volumetric fog": .62, "Cloud cover": 0, "Ambient occlusion": .9,
    "Reflections": .9, "Bloom": 1.3, "Saturation": 1.14, "Contrast": 1.08, "Exposure": 1.08, "Auto exposure": 0,
    "Film grain": .25, "Outline width": 0, "Wind (m/s)": 1.2, "Gusts": 0}})
E("GlitterFall", (0,4.9,2), (0,0,0), (7.5,1,5.5), {"VFX Emitter": {"Graph": "fx/club_glitter.json"}})
for i, cx in enumerate((-5.5, 5.5)):
    E(f"Confetti{i}", (cx,.7,-5.2), (0,0,0), (1,1,1), {"VFX Emitter": {"Graph": "fx/club_confetti.json"}})
# HazeGlow removed: additive haze stack blew out to a white dome; Sky volumetric fog + beams carry atmosphere


# ---------- polish: speakers, podium dancers, VIP tier, lasers, CO2, patrons ----------
import math as _math
import os as _os
_OFF = set(_os.environ.get("NC_OFF","").split(","))
if "speakers" not in _OFF:
    # speaker stacks flanking the stage
    for sgn in (-1, 1):
        box(f"Sub{sgn}", (sgn*5.3, 1.05, -6.0), (1.25, 1.1, 1.0), mesh(color=(.09,.09,.10), rough=.85, tiling=1), shadows=False)
        box(f"Top{sgn}", (sgn*5.15, 2.12, -6.05), (1.0, .95, .85), mesh(color=(.11,.11,.12), rough=.8, tiling=1), rot=(0, sgn*-16, 0), shadows=False)
        for ci, cy in ((0, .78), (1, 1.32)):
            E(f"SubCone{sgn}_{ci}", (sgn*5.3, cy, -5.47), (90,0,0), (.55,.07,.55),
              {"Mesh": mesh(shape="Cylinder", color=(.17,.17,.19), rough=.65, metal=.25, tiling=1, shadows=False)})
    # DJ booth monitor wedges
    for sgn in (-1, 1):
        box(f"BoothMon{sgn}", (sgn*1.45, 1.94, -6.6), (.52,.34,.3), mesh(color=(.08,.08,.09), rough=.6, metal=.3, tiling=1), rot=(-26, sgn*-12, 0), shadows=False)
if "podiums" not in _OFF:
    # podium dancers flanking the booth
    for sgn in (-1, 1):
        E(f"Podium{sgn}", (sgn*3.1, 1.07, -5.95), (0,0,0), (.62, 1.15, .62),
          {"Mesh": mesh(shape="Cylinder", color=(.22,.20,.26), rough=.4, metal=.4, tiling=1)})
        E(f"PodiumRim{sgn}", (sgn*3.1, 1.66, -5.95), (0,0,0), (.66,.06,.66),
          {"Mesh": mesh(shape="Cylinder", shading="Emission", emissive=(.85,.22,.6) if sgn < 0 else (.22,.5,.85), shadows=False)})
        E(f"PodiumDancer{sgn}", (sgn*3.1, 2.5, -5.95), (0, 180 - sgn*30, 0), (1,1,1),
          {"Model Instance": {"Path": "models/dancer.bmdl", "Tint": [1,1,1], "Cast shadows": True},
           "Animator": {"Always update": True, "Graph": "anim/dancer.json", "Speed": 1.0}})
if "eq" not in _OFF:
    # LED equalizer bars flanking the hero sign (chased by the director)
    eqi = 0
    for sgn in (-1, 1):
        for hh in (.9, 1.6, 2.2, 1.4, 1.9, 1.1):
            box(f"EQ{eqi}", (sgn*(4.9 + (eqi % 6)*.34), 1.0 + hh/2, -9.92), (.17, hh, .07),
                mesh(shading="Emission", emissive=(1.1,.3,.85), glow=1.1), shadows=False)
            eqi += 1
if "pars" not in _OFF:
    # PAR cans on the front/back trusses (lens discs chased by the director)
    pari = 0
    for tz, xs in ((-4, (-6,-3,0,3,6)), (4, (-4.5,0,4.5))):
        for px_ in xs:
            E(f"Par{pari}", (px_, 5.16, tz), (24,0,0), (.24,.3,.24),
              {"Mesh": mesh(shape="Cylinder", color=(.1,.1,.11), rough=.5, metal=.6, tiling=1, shadows=False)})
            E(f"ParLens{pari}", (px_, 5.0, tz + (.34 if tz < 0 else -.34)), (24,0,0), (.18,.03,.18),
              {"Mesh": mesh(shape="Cylinder", shading="Emission", emissive=(1,.4,.8), shadows=False)})
            pari += 1
if "lasers" not in _OFF:
    # sweeping lasers above the crowd (pivots animated by the director)
    for nm, lx, col in (("LaserL", -6.5, (0.3,1.7,0.7)), ("LaserR", 6.5, (1.7,0.35,0.55))):
        piv = E(nm, (lx, 5.25, -4), (14,0,0), (1,1,1), {})
        box(nm+"Body", (0,0,0), (.34,.2,.4), mesh(color=(.1,.1,.12), rough=.5, metal=.5, tiling=1, shadows=False), parent=piv)
        E(nm+"Beam", (0,0,6), (0,0,0), (.045,.045,12),
          {"Mesh": mesh(shape="Box", shading="Unlit", color=col, opacity=.32, shadows=False)}, parent=piv)
if "panels" not in _OFF:
    # glossy ceiling panels over the dance floor (env-reflective; true Mirror shading re-renders the scene per strip - too costly on mobile)
    for mz in (-1.5, 2.5):
        box("MirrorStrip", (0, 5.93, mz), (5.5,.05,1.4), mesh(color=(.42,.42,.48), rough=.32, metal=.75, tiling=2), shadows=False)
if "co2" not in _OFF:
    # CO2 jets on the stage lip (burst synced to the drop by graph + director)
    for sgn in (-1, 1):
        E(f"CO2Jet{sgn}", (sgn*4.2, .78, -5.05), (0,0,0), (.18,.55,.18),
          {"Mesh": mesh(shape="Cylinder", color=(.35,.35,.38), rough=.3, metal=.85, tiling=1, shadows=False)})
        E(f"CO2FX{sgn}", (sgn*4.2, 1.05, -5.05), (0,0,0), (1,1,1), {"VFX Emitter": {"Graph": "fx/club_co2.json"}})

if "vip" not in _OFF:
    # ---------- VIP tier: raised platform, bottle service, rope barrier ----------
    box("VipPlatform", (-11.2,.18,6.5), (3.6,.36,4.8), mesh(color=(.22,.2,.24), tex="marble_01", rough=.35, tiling=2.5))
    box("VipCarpet", (-11.2,.375,6.5), (3.3,.03,4.5), mesh(color=(.34,.06,.08), rough=1, tiling=2), shadows=False)
    box("VipStep", (-9.25,.09,6.5), (.5,.18,2.2), mesh(color=(.22,.2,.24), tex="marble_01", rough=.4, tiling=1.5), shadows=False)
    sofa("VipSofa1", -12.25, 5.15, 90, .36)
    sofa("VipSofa2", -12.25, 7.85, 90, .36)
    for k, tz in enumerate((5.15, 7.85)):
        box(f"VipTable{k}", (-11.15,.72,tz), (1.15,.06,.65), mesh(color=(.45,.45,.48), tex="marble_01", rough=.25, tiling=1), shadows=False)
        box(f"VipTableLeg{k}", (-11.15,.52,tz), (.12,.36,.12), mesh(color=(.2,.2,.22), rough=.5, metal=.6, tiling=1), shadows=False)
        E(f"IceBucket{k}", (-11.3,.9,tz), (0,0,0), (.34,.3,.34),
          {"Mesh": mesh(shape="Cylinder", color=(.72,.73,.76), rough=.18, metal=.95, tiling=1, shadows=False)})
        E(f"BucketBottle{k}", (-11.3,1.08,tz), (8,0,6), (.11,.42,.11),
          {"Mesh": mesh(shape="Cylinder", color=(.7,.55,.18), rough=.15, metal=.2, shading="Glass", tiling=1, shadows=False)})
        E(f"Spark{k}", (-11.24,1.34,tz+.05), (0,0,0), (.09,.09,.09),
          {"Mesh": mesh(shape="Sphere", shading="Emission", emissive=(2.2,1.4,.5), glow=2.2, shadows=False)})
    for ri, rz in enumerate((4.3, 5.9, 7.5, 8.9)):
        E(f"RopePost{ri}", (-9.35, .84, rz), (0,0,0), (.09,.95,.09),
          {"Mesh": mesh(shape="Cylinder", color=(.75,.65,.3), rough=.25, metal=.95, tiling=1, shadows=False)})
        E(f"RopeBall{ri}", (-9.35, 1.35, rz), (0,0,0), (.13,.13,.13),
          {"Mesh": mesh(shape="Sphere", color=(.78,.68,.32), rough=.2, metal=.95, tiling=1, shadows=False)})
        if ri:
            E(f"Rope{ri}", (-9.35, 1.24, (rz + (4.3,5.9,7.5,8.9)[ri-1])/2), (90,0,0), (.055,1.55,.055),
              {"Mesh": mesh(shape="Cylinder", color=(.38,.07,.1), rough=.95, tiling=1, shadows=False)})
    E("VipSign", (-12.95, 3.3, 6.5), (90,90,0), (3.4,1,1.7), {"Mesh": mesh(shape="Plane", shading="Unlit", tex="neon_vip", color=(1.3,1.3,1.3), tiling=0, shadows=False)})
    light("VipGlow", (-11.2, 2.5, 6.5), (1,.7,.45), 16, 8)
if "entrance" not in _OFF:
    # event posters on the east wall
    for pi, pz in enumerate((-3.5, 5.5)):
        E(f"Poster{pi}", (12.95, 2.6, pz), (90,-90,0), (1.35,1,1.8), {"Mesh": mesh(shape="Plane", shading="Unlit", tex="poster_club", color=(1.05,1.05,1.05), tiling=0, shadows=False)})
    # entrance: host stand, security, hostess
    box("HostStand", (1.9,.55,8.2), (.75,1.1,.5), mesh(color=(.3,.24,.18), tex="dark_wood", rough=.7, tiling=1.2))
    box("HostStandTop", (1.9,1.12,8.2), (.85,.05,.6), mesh(color=(.5,.45,.4), tex="marble_01", rough=.3, tiling=1), shadows=False)

if "patrons" not in _OFF:
    # ---------- patrons (dressed figures, social groups, couples) ----------
    def patron(name, model, pos, ry, tint, scale=(1,1,1), graph="anim/harbour.json", speed=.55):
        E(name, pos, (0,ry,0), scale, {"Model Instance": {"Path": f"models/{model}.bmdl", "Tint": list(tint), "Cast shadows": False},
            "Animator": {"Always update": True, "Graph": graph, "Speed": speed}})
    patron("Security", "petite_street", (-2.1,.9,8.55), 180, (.5,.52,.58), (1.18,1.05,1.18))
    patron("Hostess", "petite_casual", (1.9,.85,7.45), 15, (1,.92,.88))
    # at the bar, drinks on the counter
    patron("BarMan1", "dancer", (10.55,.87,-1.3), 90, (.34,.36,.44), (1.16,1.0,1.16), graph="anim/dancer.json", speed=.35)
    patron("BarWoman1", "dancer", (10.55,.85,.5), 90, (1,.92,.9), graph="anim/dancer.json", speed=.4)
    patron("BarDancer", "dancer", (10.55,.85,2.6), 90, (1,1,1), graph="anim/dancer.json", speed=.4)
    E("BarDrink1", (11.1,1.3,-1.3), (0,0,0), (1,1,1), {"Model Instance": {"Path": "models/wine_glass.bmdl", "Tint": [1,1,1], "Cast shadows": False}})
    E("BarDrink2", (11.1,1.3,.5), (0,0,0), (1,1,1), {"Model Instance": {"Path": "models/tequila.bmdl", "Tint": [1,1,1], "Cast shadows": False}})
    # VIP social circle on the platform
    for k, (mdl, tint, sc, gr, sp) in enumerate((
            ("petite_street", (.75,.72,.8), (1.14,1.03,1.14), "anim/harbour.json", .55),
            ("petite_casual", (1,.88,.82), (1,1,1), "anim/harbour.json", .55),
            ("dancer", (1,1,1), (1,1,1), "anim/dancer.json", .45),
            ("petite_street", (.62,.66,.72), (1.1,1.02,1.1), "anim/harbour.json", .55))):
        a = _math.radians(35 + k*90)
        vx, vz = -11.0 + _math.cos(a)*.85, 6.5 + _math.sin(a)*.85
        ry = _math.degrees(_math.atan2(-11.0 - vx, 6.5 - vz))
        patron(f"VipGuest{k}", mdl, (vx, 1.21, vz), ry, tint, sc, gr, sp)
    # lounge conversation pair by Sofa1
    pass  # lounge pair cut: petite skinned cost
    pass
    # couples dancing at the floor corners (women animated by the director)
    patron("CoupleM1", "dancer", (-3.35,.9,4.3), 90, (.3,.32,.4), (1.16,1.0,1.16), graph="anim/dancer.json", speed=.55)
    patron("CoupleW1", "dancer", (-2.8,.93,4.3), -90, (1,1,1), graph="anim/dancer.json", speed=.9)
    patron("CoupleM2", "dancer", (3.35,.9,-.3), -90, (.38,.4,.48), (1.16,1.0,1.16), graph="anim/dancer.json", speed=.55)
    patron("CoupleW2", "dancer", (2.8,.93,-.3), 90, (1,1,1), graph="anim/dancer.json", speed=.9)

# ---------- people: player ----------
pid = E("Player", (0,.3,8.6), (0,180,0), (1,1,1),
        {"Character": {}, "Script": {"Path": "scripts/nightclub_player.lua"}})
E("Body", (0,0,0), (0,0,0), (1,1,1), {
    "Model Instance": {"Path": "models/petite_casual.bmdl", "Tint": [1,1,1], "Cast shadows": True},
    "Animator": {"Always update": True, "Graph": "anim/harbour.json", "Speed": 1.0},
    "Foot IK": {}}, parent=pid)
E("PlayerGlass", (.38,-.28,.42), (10,20,0), (1,1,1), {"Model Instance": {"Path": "models/wine_glass.bmdl", "Tint": [1,1,1], "Cast shadows": False}}, parent=ents[-1]["id"])
ents[-1]["visible"] = False
E("Eyes", (0,2.2,12), (0,0,0), (1,1,1), {"Camera": {"Field of view": 58, "Near": .08, "Far": 120}})
E("ClubDirector", (0,3,0), (0,0,0), (1,1,1), {"Script": {"Path": "scripts/nightclub.lua"}})

out = {"version": 1, "entities": ents}
with open(os.path.join(ROOT, "content/levels/nightclub.blevel"), "w") as f:
    json.dump(out, f, indent=1)
print("wrote nightclub.blevel:", len(ents), "entities")
