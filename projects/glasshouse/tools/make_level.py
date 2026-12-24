#!/usr/bin/env python3
"""Writes the starting levels. After this they are ordinary .blevel files: edit them in Black Editor."""
import json, math, random
from pathlib import Path
OUT = Path(__file__).resolve().parent.parent / "content/levels"
class L:
    def __init__(s): s.e = []; s.n = 0
    def add(s, name, pos=(0,0,0), rot=None, scale=None, parent=0, **k):
        s.n += 1; d = dict(id=s.n, name=name, pos=list(pos)); c = {}
        if parent: d["parent"] = parent
        if rot: d["rot"] = list(rot)
        if scale: d["scale"] = list(scale)
        for a in ("visible", "template", "open"):
            if a in k: d[a] = k.pop(a)
        d["components"] = k.pop("c", {}); s.e.append(d); return s.n
    def box(s, name, pos, size, tex="", col=(.8,.8,.8), body="Static", parent=0, rot=None, shape="Box", mass=20, **m):
        mesh = {"Shape": shape, "Texture": tex, "Color": list(col), "Roughness": m.pop("rough", 1 if tex else .6), "Metallic": m.pop("metal", 1 if tex else 0), "Tiling (m)": m.pop("tile", 2)}
        mesh.update({k.replace("_", " "): v for k, v in m.items()}); c = {"Mesh": mesh}
        if body: c["Rigid Body"] = {"Type": body, "Mass": mass}
        return s.add(name, pos, rot, size, parent, c=c)
    def glass(s, pos, size, parent=0, rot=None, col=(.82,.93,.95), density=26):
        return s.add("Glass", pos, rot, size, parent, c={"Mesh": {"Shape": "Box", "Shading": "Glass", "Color": list(col), "Roughness": .04, "Metallic": 0, "Opacity": .2, "Cast shadows": False}, "Rigid Body": {"Type": "Static"}, "Breakable Glass": {"Shard density": density}})
    def model(s, name, pos, rot=0, scale=1, body=None, parent=0, mass=20, **k):
        c = {"Model Instance": {"Path": f"models/{name}.bmdl"}}
        if body: c["Rigid Body"] = {"Type": body, "Mass": mass}
        return s.add(k.get("label", name.replace("_", " ").strip("0123456789 ").capitalize()), pos, (0, rot, 0), (scale,)*3, parent, c=c)
    def wall(s, x, z, length, rot, height=3.6, windows=(), tex="plastered_wall_04", col=(.86,.8,.74)):
        """Wall along its local X with window openings: (centre, width, sill, head)."""
        g = s.add("Wall", (x, 0, z), (0, rot, 0)); T = .24; cur = -length/2
        def seg(a, b, y0, y1):
            if b - a > .01 and y1 - y0 > .01: s.box("Wall panel", ((a+b)/2, (y0+y1)/2, 0), (b-a, y1-y0, T), tex, col, parent=g, tile=2.4)
        for c, w, y0, y1 in sorted(windows):
            a, b = c - w/2, c + w/2; seg(cur, a, 0, height); seg(a, b, 0, y0); seg(a, b, y1, height); cur = b; f = .07; fc = (.9,.88,.84)
            for px, py, sx, sy in ((a+f/2, (y0+y1)/2, f, y1-y0), (b-f/2, (y0+y1)/2, f, y1-y0), (c, y1-f/2, w-2*f, f)): s.box("Window frame", (px, py, 0), (sx, sy, T+.06), "", fc, parent=g)
            s.box("Window sill", (c, y0+.03, 0), (w+.12, .06, T+.16), "", fc, parent=g); n = max(1, round((w-2*f)/1.25)); pw = (w-2*f)/n
            for i in range(n):
                s.glass((a+f+pw*(i+.5), (y0+.06+y1-f)/2, 0), (pw-.05, y1-y0-f-.08, .016), g)
                if i: s.box("Window bar", (a+f+pw*i, (y0+y1)/2, 0), (.05, y1-y0-f, .07), "", fc, parent=g)
        seg(cur, length/2, 0, height); s.box("Wall cap", (0, height+.05, 0), (length+.1, .1, T+.14), "concrete_panels", (.8,.78,.76), parent=g); return g

def cloth(w, name, pos, col, rot=None, parent=0, tex="", graph="", rough=.85, metal=0, tile=1, nstr=1, bone=None, **k):
    """Cloth component on an entity; keyword arguments are the component's fields, with _ for spaces."""
    names = {"Bend_around": "Bend around (deg)", "Rate": "Steps per second", "Tears": "Tears at stretch (%)"}; c = {"Mesh": {"Texture": tex, "Color": list(col), "Roughness": rough, "Metallic": metal, "Tiling (m)": tile, "Normal strength": nstr, **({"Shader graph": graph} if graph else {})}, "Cloth": {names.get(a, a.replace("_", " ")): v for a, v in k.items()}}
    if bone: c["Attach to bone"] = {**bone, "Character axes": True}
    return w.add(name, pos, rot, None, parent, c=c)

def player(w, at, rot=0, cape=True):
    p = w.add("Player", at, (0, rot, 0), open=True, c={"Character": {"Radius": .25, "Height": 1.65}, "Script": {"Path": "scripts/player.lua"}})
    b = w.add("Body", parent=p, c={"Model Instance": {"Path": "models/petite_street.bmdl"}, "Animator": {"Always update": True, "Graph": "anim/player.json"}, "Foot IK": {}})
    g = w.add("Pistol", parent=b, c={"Attach to bone": {"Bone": "RightHand", "Offset": [0, .02, -.01]}}); dk, st = (.24,.25,.28), (.5,.52,.56)
    w.box("Slide", (0, .052, .045), (.026, .03, .19), "", st, None, g, metal=1, rough=.3); w.box("Frame", (0, .03, .035), (.023, .018, .165), "", dk, None, g, metal=.7, rough=.45)
    w.box("Grip", (0, -.022, -.022), (.026, .095, .042), "", (.18,.17,.17), None, g, (14,0,0), rough=.8); w.box("Trigger guard", (0, .006, .03), (.012, .006, .05), "", dk, None, g, metal=.7, rough=.45)
    w.box("Barrel", (0, .052, .143), (.013, .01, .013), "", dk, None, g, (90,0,0), "Cylinder", metal=1, rough=.35); w.box("Sight", (0, .071, .125), (.004, .009, .009), "", (1,.5,.2), None, g, Emissive=[1,.35,.1], Glow=3)
    if cape: cloth(w, "Cape", (0,0,0), (.58,.13,.13), parent=b, bone={"Bone": "Spine2", "Offset": [0, .12, -.15], "Rotation": [0, 180, 0]}, Shape="Sheet", Fabric="Wool", Pinned="Top edge", Width=.34, Height=.95, Bend_around=70, Cell_size=.055, Fullness=1.35, Thickness=.008, Collider_margin=.01)
    w.add("Eyes", (at[0], 1.6, at[2]-3.2), (4, rot, 0), c={"Camera": {"Field of view": 62}}); return p

def dancer(w, at, rot=0, col=(.93,.88,.78)):
    """Dances one long clip in a two-piece gown. The bodice is fitted, so it only follows the chest; the skirt swings free against the body."""
    d = w.add("Dancer", at, (0,rot,0), c={"Model Instance": {"Path": "models/dancer.bmdl"}, "Animator": {"Always update": True, "Graph": "anim/dancer.json"}, "Script": {"Path": "scripts/dance.lua"}})
    cloth(w, "Bodice", (0,0,0), col, parent=d, tex="gown_satin", graph="gown_graph", rough=.3, nstr=.35, bone={"Bone": "Spine1", "Offset": [.002,.18,0], "Rotation": [0,90,0]}, Shape="Tube", Fabric="Denim", Pinned="Four corners", Radius=.178, Bottom_radius=.14, Depth_ratio=.88, Height=.25, Cell_size=.04, Collide_with_characters=False, Collide_with_other_cloth=False, Push_objects=0)
    cloth(w, "Gown", (0,0,0), col, parent=d, tex="gown_satin", graph="gown_graph", rough=.3, nstr=.35, bone={"Bone": "Spine", "Offset": [.012,.075,0], "Rotation": [0,90,0]}, Shape="Tube", Fabric="Silk", Pinned="Top edge", Radius=.134, Bottom_radius=.42, Depth_ratio=.78, Height=1.0, Cell_size=.05, Fullness=1.35, Ignore_arms=True, Collide_with_other_cloth=False, Push_objects=0)
    cloth(w, "Cape", (0,0,0), col, parent=d, tex="cape_chiffon", graph="cape_graph", rough=.54, nstr=.3, bone={"Bone": "Spine2", "Offset": [0,.17,-.13], "Rotation": [0,180,0]}, Shape="Sheet", Fabric="Silk", Pinned="Top edge", Width=.46, Height=1.28, Cell_size=.05, Fullness=1.25, Bend_around=35, Ignore_arms=True, Collide_with_other_cloth=False, Push_objects=0)
    return d

def templates(w):
    t = w.add("Templates", (0, 0, 0))
    d = w.add("Drone", (0, -6, 0), parent=t, template=True, c={"Mesh": {"Shape": "Sphere", "Color": [.82,.84,.88], "Roughness": .28, "Metallic": .85}, "Rigid Body": {"Type": "Kinematic"}, "Script": {"Path": "scripts/drone.lua"}}, scale=(.52,.52,.52))
    r = w.add("Ring", parent=d, c={}); w.box("Ring mesh", (0,0,0), (1.55,1.55,1.55), "", (.2,.21,.24), None, r, (90,0,0), "Torus", metal=.9, rough=.35)
    for i in range(3): a = i*2.0944; w.box("Fin", (math.cos(a)*.8, math.sin(a)*.8, -.05), (.2,.07,.5), "", (.95,.5,.18), None, r, (0,0,math.degrees(a)), rough=.45)
    w.box("Eye", (0,0,.4), (.42,.42,.3), "", (.1,.02,.02), None, d, None, "Sphere", Emissive=[1,.2,.1], Glow=5); w.box("Eye rim", (0,0,.36), (.5,.12,.5), "", (.12,.12,.13), None, d, (90,0,0), "Cylinder", metal=.8, rough=.4)
    b = w.add("Bolt", (0,-6,0), parent=t, template=True, scale=(.13,.13,.13), c={"Mesh": {"Shape": "Sphere", "Color": [.1,.02,.02], "Emissive": [1,.28,.12], "Glow": 22, "Cast shadows": False}, "Light": {"Color": [1,.45,.25], "Intensity": 5, "Radius": 3.4}})
    w.add("Scrap", (0,-6,0), parent=t, template=True, scale=(.2,.05,.26), c={"Mesh": {"Shape": "Box", "Color": [.5,.5,.55], "Roughness": .4, "Metallic": .8}, "Rigid Body": {"Type": "Dynamic", "Mass": 2, "Bounce": .3}})
    p = w.add("Pickup", (0,-6,0), parent=t, template=True, c={"Light": {"Color": [.4,1,.6], "Intensity": 5, "Radius": 2.6}})
    for s in ((.3,.1,.1), (.1,.3,.1)): w.box("Cross", (0,0,0), s, "", (.1,.4,.2), None, p, Emissive=[.25,1,.45], Glow=4)

def lamp(w, x, z, r=0):
    g = w.add("Street light", (x,0,z), (0,r,0)); w.model("street_lamp_01", (0,0,0), parent=g); w.box("Lamp collider", (0,1.8,0), (.14,3.6,.14), parent=g); w.e[-1]["visible"] = False
    w.add("Lamp glow", (0,3.3,0), parent=g, c={"Light": {"Color": [1,.82,.55], "Intensity": 26, "Radius": 9, "Only after dark": True}})

def main_level():
    random.seed(4); w = L(); s = w.add("Light", open=True)
    w.add("Sky", (0,0,0), parent=s, c={"Sky and sun": {"Time of day": 15.6, "Sun yaw": -50, "Day length (s)": 1500, "Sun strength": 3.1, "Ambient": 1.2, "Volumetric fog": .035, "Contrast": 1.03, "Outline width": 0, "Bloom": .8, "Wind (m/s)": 1.7, "Wind heading": 55, "Gusts": .9}})
    player(w, (0, .02, -11)); w.add("Game", c={"Script": {"Path": "scripts/game.lua"}})
    A = 17; g = w.add("Ground"); w.box("Floor", (0,-.25,0), (2*A+1,.5,2*A+1), "concrete_pavement_02", (.86,.85,.84), parent=g, tile=3); w.box("Street", (0,-.45,0), (120,.5,120), "asphalt_04", (.75,.75,.78), parent=g, tile=4)
    for x, z, sx, sz in ((0,-7.6,9,.35), (0,7.6,9,.35), (-7.6,0,.35,9), (7.6,0,.35,9)): w.box("Kerb", (x,.03,z), (sx,.1,sz), "concrete_panels", (.72,.72,.74), parent=g)
    # boundary with big street windows
    W = [(-11.5,3.8,.7,2.9), (-5.7,3.8,.7,2.9), (5.7,3.8,.7,2.9), (11.5,3.8,.7,2.9)]
    w.wall(0, A, 2*A, 0, 3.8, W, col=(.84,.76,.68)); w.wall(0, -A, 2*A, 180, 3.8, W, col=(.84,.76,.68)); w.wall(A, 0, 2*A, 90, 3.8, W, col=(.72,.77,.8)); w.wall(-A, 0, 2*A, -90, 3.8, W, col=(.72,.77,.8))
    for sx in (-1,1):
        for sz in (-1,1): w.box("Corner pillar", (sx*A,2.1,sz*A), (.9,4.2,.9), "concrete_panels", (.8,.79,.78), tile=1.6)
    # the glass house: 10 x 10 m, steps on two sides, open doorways north and south
    H = w.add("Glasshouse frame"); w.box("Plinth", (0,.09,0), (10.6,.18,10.6), "concrete_floor_worn_001", (.92,.9,.88), parent=H, tile=2.5); rib = (.2,.23,.24)
    for sx in (-1,1):
        for sz in (-1,1): w.box("Post", (sx*5,1.88,sz*5), (.2,3.4,.2), "", rib, parent=H, metal=.6, rough=.4)
    for sgn in (-1,1):
        w.box("Beam", (0,3.5,sgn*5), (10.2,.18,.2), "", rib, parent=H, metal=.6, rough=.4); w.box("Beam", (sgn*5,3.5,0), (.2,.18,10.2), "", rib, parent=H, metal=.6, rough=.4)
        for x in (-2.95,-1.1,1.1,2.95): w.box("Mullion", (x,1.8,sgn*5), (.09,3.24,.12), "", rib, parent=H, metal=.6, rough=.4)
        for a, b in ((-4.9,-3),(-2.9,-1.15),(1.15,2.9),(3,4.9)): w.glass(((a+b)/2, 1.8, sgn*5), (b-a, 3.2, .018), H)
        for z in (-2.5,0,2.5): w.box("Mullion", (sgn*5,1.8,z), (.12,3.24,.09), "", rib, parent=H, metal=.6, rough=.4)
        for a, b in ((-4.9,-2.55),(-2.45,-.05),(.05,2.45),(2.55,4.9)): w.glass((sgn*5, 1.8, (a+b)/2), (.018, 3.2, b-a), H)
    for i in range(-2,3): w.box("Rafter", (i*2.4,3.68,0), (.1,.2,10.2), "", rib, parent=H, metal=.6, rough=.4)
    for i in range(4):
        for k in range(2): w.glass(((i-1.5)*2.4, 3.8, (k-.5)*5), (2.3,.02,4.9), H, col=(.85,.95,.92), density=20)
    for sgn in (-1,1): cloth(w, "Door curtain", (0,3.38,sgn*4.86), (.93,.9,.82), parent=H, Tears=90, Shape="Sheet", Fabric="Cotton", Pinned="Top edge", Width=1.9, Height=2.3, Fullness=1.45, Cell_size=.11, Thickness=.02, Active_distance=16, Collide_with_bodies=False)
    for x, z, r, col in ((-8.6,-16.72,0,(.78,.3,.2)),(8.6,-16.72,0,(.2,.45,.62)),(-8.6,16.72,180,(.2,.45,.62)),(8.6,16.72,180,(.78,.3,.2))):
        g = w.add("Banner", (x,3.62,z), (0,r,0)); w.box("Banner rod", (0,0,0), (.05,1.5,.05), "", rib, None, g, (0,0,90), "Cylinder", metal=.8, rough=.35); cloth(w, "Banner cloth", (0,-.03,.02), col, parent=g, Tears=90, Shape="Sheet", Fabric="Nylon", Pinned="Top edge", Width=1.25, Height=2.5, Cell_size=.125, Active_distance=18, Collide_with_characters=False)
    # planting inside
    for x, z, r in ((-3.4,-3.4,0),(3.4,-3.4,0),(-3.4,3.4,0),(3.4,3.4,0),(-3.9,0,90),(3.9,0,90)):
        w.model("planter_box_01", (x,.18,z), r, 1.35, "Static")
        for k in (-.36,0,.36): dx, dz = (k,0) if r == 0 else (0,k); w.model("potted_plant_04", (x+dx,.46,z+dz), random.randrange(360), 2.6+random.random()*1.1)
    w.model("painted_wooden_bench", (0,.18,2.2), 180, 1.15, "Static"); w.box("Pedestal", (0,.55,0), (.75,.75,.75), "concrete_panels", (.9,.88,.86), tile=1); w.box("Sculpture", (0,1.42,0), (.75,.75,.75), "", (.95,.62,.3), None, metal=1, rough=.16, shape="Torus", rot=(72,20,0)); w.box("Sculpture core", (0,1.42,0), (.42,.42,.42), "", (.92,.93,.95), None, shape="Sphere", metal=1, rough=.06)
    # cover: free standing windows, containers, barriers
    for x, z, r in ((-10.5,-6,90),(10.5,6,90),(-9.5,9.5,0),(9.5,-9.5,0)): w.wall(x, z, 4.4, r, 2.6, [(0,3.2,.55,2.2)], "concrete_panels", (.82,.8,.78))
    def container(x, z, r, col):
        g = w.add("Container", (x,0,z), (0,r,0)); w.box("Shell", (0,1.25,0), (5.6,2.4,2.3), "box_profile_metal_sheet", col, parent=g, tile=1.7)
        for sx in (-1,1):
            for sz in (-1,1): w.box("Corner post", (sx*2.78,1.27,sz*1.13), (.16,2.54,.16), "", tuple(c*.7 for c in col), parent=g, rough=.55, metal=.3)
        w.box("Roof", (0,2.5,0), (5.7,.08,2.4), "rusty_painted_metal", col, parent=g); return g
    container(-13.4, 3.5, 90, (.85,.42,.26)); container(13.4, -3, 90, (.3,.55,.66)); container(3.5, 13.6, 0, (.62,.66,.36))
    w.box("Ramp", (-13.4,1.02,-1.45), (1.8,.12,5.0), "metal_plate_02", (.8,.8,.82), rot=(-29,0,0), tile=1.2)
    for x, z, r in ((-3.5,-13.2,8),(-1.8,-13.1,-4),(3.2,-12.9,12),(12.6,3.4,86),(12.7,5.1,94),(-6.5,13.1,3),(-12.2,-11.6,40)): w.model("concrete_road_barrier", (x,.01,z), r, 1.15, "Static")
    for x, z, r in ((-11.6,-1.7,20),(-11.2,-2.5,75),(6.4,12.0,10),(6.2,12.9,48),(11.6,-11.8,30),(8.2,1.2,64)): w.model("wooden_crate_02", (x,.02,z), r, 1.2, "Dynamic", mass=14)
    w.model("wooden_crate_02", (-11.5,.58,-1.9), 60, 1.2, "Dynamic", mass=14)
    for x, z in ((11.4,-5.6),(12.0,-5.9),(11.7,-6.5),(-11.9,7.2),(-11.4,7.7),(-7,-12.8),(.4,14.6)): w.model("Barrel_01", (x,.02,z), random.randrange(360), 1.05, "Dynamic", mass=18, label="Barrel")
    w.model("portable_generator", (15.2,.0,-9.6), 90, 1.3, "Static"); w.model("fire_hydrant", (-15.6,0,-13.6), 40, 1, "Static"); w.model("painted_wooden_bench", (-15.8,0,11), 90, 1.15, "Static"); w.model("painted_wooden_bench", (15.8,0,11.6), -90, 1.15, "Static")
    w.model("security_camera_01", (-16.5,3.4,-16.4), 45, 1.4); w.model("security_camera_01", (16.5,3.4,16.4), 225, 1.4)
    for x, z in ((-14.6,-14.4),(14.6,-14.4),(-14.6,14.4),(14.6,14.4)): w.model("planter_box_01", (x,0,z), 45 if x*z > 0 else -45, 1.7, "Static"); [w.model("potted_plant_04", (x+k*(.4 if x*z > 0 else .4),.36,z-k*(.4 if x*z > 0 else -.4)), random.randrange(360), 3.6) for k in (-.8,0,.8)]
    for x, z in ((-7.5,-7.5),(7.5,-7.5),(-7.5,7.5),(7.5,7.5)): lamp(w, x, z, 45)
    w.add("Glasshouse lamp", (0,3,0), c={"Light": {"Color": [1,.86,.62], "Intensity": 20, "Radius": 9, "Only after dark": True}})
    # skyline outside the walls
    c = w.add("City"); cols = [(.66,.62,.6),(.55,.58,.64),(.7,.6,.52),(.5,.52,.55)]
    for i in range(26):
        a = i/26*2*math.pi+random.random()*.12; r = 32+random.random()*18; h = 7+random.random()*20; b = 6+random.random()*5
        w.box("Building", (math.cos(a)*r, h/2-.3, math.sin(a)*r), (b,h,b), random.choice(["concrete_panels","plastered_wall_04"]), random.choice(cols), None, c, (0,math.degrees(-a)+random.randrange(-8,8),0), tile=4)
    s = w.add("Spawn points")
    for x, y, z in ((-13,4.2,-13),(13,4.2,-13),(-13,4.2,13),(13,4.2,13),(0,4.9,13),(13.4,4.4,3),(-13.4,4.6,9),(0,2.2,0)): w.add("Spawn", (x,y,z), parent=s)
    templates(w); return w

def polygon():
    w = L(); s = w.add("Light", open=True); w.add("Sky", parent=s, c={"Sky and sun": {"Time of day": 14.5, "Sun yaw": 30, "Volumetric fog": .12, "Outline width": 0}}); player(w, (0,.02,-5))
    w.box("Floor", (0,-.25,0), (40,.5,40), "concrete_floor_worn_001", (.85,.85,.85), tile=3)
    for i in range(5): w.box("Step", (-6, .09+i*.18, 1+i*.4), (2.4,.18+i*.36-i*.18,.4), "concrete_panels", (.8,.8,.8))
    w.box("Slope", (-9.5,.55,2.4), (2.6,.2,5), "concrete_panels", (.8,.8,.8), rot=(-16,0,0)); w.wall(0, 5, 9, 0, 3.2, [(-2.6,2.4,.7,2.6),(2.2,2.8,.4,2.7)])
    for i in range(6): w.box("Material ball", (4+i*.0+(i%3)*1.2, .45, -1+(i//3)*1.4), (.8,.8,.8), "", (.95,.55,.3) if i > 2 else (.8,.82,.85), None, shape="Sphere", metal=1 if i > 2 else 0, rough=.08+.4*(i%3))
    for i in range(10): w.box("Crate", (-3+(i%4)*.56+(i//4)*.28, .28+(i//4)*.56, 1.6), (.54,.54,.54), "wood" if False else "metal_plate_02", (.8,.7,.55), "Dynamic", mass=9, tile=1)
    w.add("Game"); return w

def cloth_level():
    w = L(); s = w.add("Light", open=True); w.add("Sky", parent=s, c={"Sky and sun": {"Time of day": 15, "Sun yaw": 30, "Volumetric fog": .1, "Outline width": 0, "Wind (m/s)": 1.5, "Wind heading": 70, "Gusts": .8}}); player(w, (0,.02,-6)); w.add("Game")
    w.box("Floor", (0,-.25,0), (40,.5,40), "concrete_floor_worn_001", (.85,.85,.85), tile=3); wood = (.36,.24,.15); steel = (.6,.62,.65)
    w.box("Ball", (-4.2,.8,1), (1.1,1.1,1.1), "", (.9,.88,.84), None, shape="Sphere", rough=.35); w.box("Ball stand", (-4.2,.14,1), (.7,.28,.7), "concrete_panels", (.8,.8,.8), shape="Cylinder"); w.e[-2]["components"]["Rigid Body"] = {"Type": "Static"}
    cloth(w, "Silk sheet", (-4.2,1.75,2.1), (.95,.42,.2), (90,0,0), rough=.32, Shape="Sheet", Fabric="Silk", Pinned="None", Width=2.2, Height=2.2, Cell_size=.075)
    t = w.add("Table", (-1.4,0,1.6)); w.box("Top", (0,.76,0), (1.1,.05,1.1), "", wood, parent=t)
    for x in (-.48,.48):
        for z in (-.48,.48): w.box("Leg", (x,.37,z), (.06,.74,.06), "", wood, parent=t)
    cloth(w, "Tablecloth", (-1.4,.84,2.45), (.86,.88,.92), (90,0,0), Shape="Sheet", Fabric="Cotton", Pinned="None", Width=1.7, Height=1.7, Cell_size=.07, Collider_margin=.012)
    p = w.add("Flag pole", (2.2,0,4.4)); w.box("Pole", (0,2,0), (.07,4,.07), "", steel, parent=p, shape="Cylinder", metal=1, rough=.3); cloth(w, "Flag", (.05,3.9,0), (.2,.42,.8), parent=p, Shape="Sheet", Fabric="Nylon", Pinned="Left edge", Width=1.7, Height=1.05, Cell_size=.075)
    d = w.add("Doorway", (2.4,0,0))
    for x in (-1.3,1.3): w.box("Post", (x,1.25,0), (.12,2.5,.12), "", wood, parent=d)
    w.box("Rod", (0,2.42,0), (.04,2.6,.04), "", steel, None, d, (0,0,90), "Cylinder", metal=1, rough=.3); w.box("Lintel", (0,2.56,0), (2.72,.12,.12), "", wood, parent=d)
    for x in (-.6,.6): cloth(w, "Curtain", (x,2.38,0), (.88,.84,.72), parent=d, Shape="Sheet", Fabric="Cotton", Pinned="Top edge", Width=1.1, Height=2.25, Fullness=1.5, Cell_size=.085)
    w.box("Ring", (5.6,.5,1.4), (1.2,1.2,1.2), "", (.9,.6,.3), "Static", shape="Torus", metal=1, rough=.2); cloth(w, "Towel", (5.6,1.15,2.1), (.5,.72,.55), (90,0,0), Shape="Sheet", Fabric="Wool", Pinned="None", Width=1.0, Height=1.4, Cell_size=.07, Self_collision=True, Thickness=.012)
    b = w.add("Mannequin", (0,0,2.6), (0,180,0), c={"Model Instance": {"Path": "models/petite_street.bmdl"}, "Animator": {"Graph": "anim/player.json"}})
    cloth(w, "Skirt", (0,0,0), (.55,.16,.34), parent=b, rough=.6, bone={"Bone": "Hips", "Offset": [0, .07, -.002]}, Shape="Tube", Fabric="Cotton", Pinned="Top edge", Radius=.176, Bottom_radius=.36, Depth_ratio=.76, Height=.5, Cell_size=.05, Fullness=1.15, Collider_margin=.008, Ignore_arms=True)
    # cloth that carries things: a net between four posts, with a ball and a barrel dropped in
    for x in (-8.9,-7.1):
        for z in (.9,2.7): w.box("Net post", (x,.95,z), (.08,1.9,.08), "", steel, shape="Cylinder", metal=1, rough=.3)
    cloth(w, "Net", (-8,1.88,2.62), (.16,.5,.62), (90,0,0), Shape="Sheet", Fabric="Denim", Pinned="Four corners", Width=1.64, Height=1.64, Cell_size=.082)
    w.box("Beach ball", (-8,2.12,1.8), (.42,.42,.42), "", (.95,.75,.2), "Dynamic", shape="Sphere", mass=.45, rough=.4)
    # one cloth over another, over an imported model
    w.model("fire_hydrant", (8.4,0,1.4), 30, body="Static")
    cloth(w, "Under sheet", (8.4,1.12,2.0), (.9,.88,.82), (90,0,0), Shape="Sheet", Fabric="Cotton", Pinned="None", Width=1.2, Height=1.2, Cell_size=.07)
    cloth(w, "Over sheet", (8.45,1.4,1.85), (.75,.16,.2), (90,0,0), rough=.4, Shape="Sheet", Fabric="Silk", Pinned="None", Width=.95, Height=.95, Cell_size=.068)
    dancer(w, (-4.2,0,5.4), 90)
    # shoot this one: it tears
    w.box("Banner rail", (5.2,2.65,4.2), (.05,1.7,.05), "", steel, None, rot=(0,0,90), shape="Cylinder", metal=1, rough=.3); cloth(w, "Tearing banner", (5.2,2.62,4.2), (.2,.55,.33), Shape="Sheet", Fabric="Cotton", Pinned="Top edge", Width=1.5, Height=1.9, Cell_size=.08, Tears=70)
    return w

def glass():
    w = L(); s = w.add("Light", open=True); w.add("Sky", parent=s, c={"Sky and sun": {"Time of day": 10, "Sun yaw": 60, "Volumetric fog": .1, "Outline width": 0}}); player(w, (0,.02,-4)); w.box("Floor", (0,-.25,0), (30,.5,30), "plastered_wall_04", (.7,.6,.52), tile=3)
    w.wall(0, 2, 10, 0, 3.4, [(-3,1.4,.9,2.4),(1,3,.4,2.8)], col=(.66,.55,.47))
    for i in range(6): w.glass((-5+i*2, 1.05, 6), (1.6,2,.02), density=16+i*8)
    return w
for n, f in (("glasshouse", main_level), ("polygon", polygon), ("glass", glass), ("cloth", cloth_level)):
    w = f(); (OUT/f"{n}.blevel").write_text('{"version":1,"entities":[\n' + ",\n".join(json.dumps(e, separators=(",", ":")) for e in w.e) + "\n]}\n"); print(n, len(w.e))
