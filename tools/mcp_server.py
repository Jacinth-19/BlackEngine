#!/usr/bin/env python3
"""
mcp_server - Model Context Protocol server for the BlackEngine editor/player.

Stdlib-only MCP server over stdio (newline-delimited JSON-RPC 2.0). It
formalizes the CLI surface an agent (or human) otherwise drives by hand:
project status, level/script discovery, Lua API search, headless player runs
and screenshots, prebuilt-player packaging, CI lane planning and CI runs.

Tools:
  blackengine_status          binaries, project, version (sha256 of player)
  blackengine_list_levels     every .blevel under projects/*/content/levels
  blackengine_list_scripts    every .lua under projects/*/content/scripts
  blackengine_api_search      grep the Lua API registrations in src/runtime
  blackengine_run_level       headless player run (--level/--frames/--shot…)
  blackengine_package         tools/package_game.py (prebuilt-player export)
  blackengine_verify_package  re-hash a packaged dir against its manifest
  blackengine_ci_plan         tools/ci_plan.py for a changed-file list
  blackengine_run_ci          tools/ci.sh (optionally restricted to lanes)
  blackengine_level_*           .blevel scene ops: info/list/get/add/remove/set_transform/
                                add_component/set_component_field/remove_component/duplicate/
                                rename/validate (file edits, atomic writes)
  blackengine_project_info      black.project.json + level/script inventory
  blackengine_assets_list       content/ file listing (dir/ext filters)
  blackengine_script_info       Lua hooks/size/lines for a script
  blackengine_search_code       substring search over src/ and project scripts
  blackengine_cook_model        blackcook model (glTF/FBX/USD -> .bmdl)
  blackengine_cook_texture      blackcook texture (-> .btex/.ktx2)
  blackengine_cook_video        blackcook video (MP4/WebM/GIF/frames -> .bvid + wav)
  blackengine_cook_aseprite     blackcook aseprite (JSON/binary Aseprite -> atlas + tag clips)
  blackengine_check_normals     blackcook check --normals (validate tangent-space normal maps)
  blackengine_cook_tileset      blackcook tileset (PNG -> .btex + .btset)
  blackengine_cook_tilemap      blackcook tilemap (Tiled JSON -> .btile)
  blackengine_validate_level    player --validate smoke load of a level
  blackengine_bake_gi           headless indirect-light bake -> <level>.blevel.gi
  blackengine_build             cmake --build the engine (optional target)
  blackengine_git_info          read-only git status/log/HEAD

CLI parity (jasperengine-editor call equivalent):
  python3 tools/mcp_server.py --list-tools
  python3 tools/mcp_server.py --call blackengine_level_info '{"level":"levels/shoe_test.blevel"}'

Run:  python3 tools/mcp_server.py            (speaks MCP on stdin/stdout)
Test: python3 tools/mcp_server.py --self-test

Env:  BLACKENGINE_ROOT  override repo root detection.
Security: local development tool. blackengine_run_level / _run_ci execute
binaries on this machine by design; do not expose this server to untrusted
clients as-is.
"""

import copy
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

PROTOCOL_VERSION = "2024-11-05"


def find_root() -> Path:
    env = os.environ.get("BLACKENGINE_ROOT")
    if env:
        return Path(env).resolve()
    here = Path(__file__).resolve().parent.parent
    if (here / "projects" / "glasshouse").is_dir():
        return here
    cwd = Path.cwd()
    if (cwd / "projects" / "glasshouse").is_dir():
        return cwd
    return here


ROOT = find_root()


def sha256_short(p: Path, n=12):
    if not p.is_file():
        return None
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()[:n]


def player_env():
    """Match tools/ci.sh: sysroot libs + llvmpipe Vulkan on this sandbox,
    harmless no-ops on a normal dev machine."""
    env = dict(os.environ)
    sysroot = Path.home() / "build" / "dl" / "sys" / "usr"
    lib = sysroot / "lib" / "x86_64-linux-gnu"
    if lib.is_dir():
        env["LD_LIBRARY_PATH"] = str(lib) + os.pathsep + env.get("LD_LIBRARY_PATH", "")
        env.setdefault("VK_ICD_FILENAMES", "/usr/share/vulkan/icd.d/lvp_icd.json")
        layers = sysroot / "share" / "vulkan" / "explicit_layer.d"
        if layers.is_dir():
            env.setdefault("VK_LAYER_PATH", str(layers))
        # Sandboxes may lack a system/sysroot Vulkan loader (libvulkan.so.1);
        # borrow any bundled one so headless player runs still work.
        if not (lib / "libvulkan.so.1").exists():
            for cand in sorted(Path("/opt/playwright/browsers").glob("chromium-*/chrome-linux64/libvulkan.so.1")):
                env["LD_LIBRARY_PATH"] = str(cand.parent) + os.pathsep + env["LD_LIBRARY_PATH"]
                break
    env.setdefault("BLACK_AUDIO_NULL", "1")
    # Headless dev boxes (CI sandboxes) run the player on a private Xvfb,
    # exactly like tools/ci.sh; a desktop session just uses its DISPLAY.
    if not env.get("DISPLAY"):
        env["DISPLAY"] = ":7"
        probe = subprocess.run(["xdpyinfo", "-display", ":7"], capture_output=True)
        if probe.returncode != 0:
            try:
                subprocess.Popen(["Xvfb", ":7", "-screen", "0", "1600x900x24"],
                                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                 start_new_session=True)
                time.sleep(1)
            except Exception:
                pass
    return env


def run(cmd, cwd=None, timeout=300):
    t0 = time.time()
    try:
        p = subprocess.run(cmd, cwd=cwd, env=player_env(), capture_output=True,
                           text=True, timeout=timeout)
        return p.returncode, (p.stdout or "") + (p.stderr or ""), time.time() - t0
    except subprocess.TimeoutExpired as e:
        out = ((e.stdout or b"").decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or "")) \
            + ((e.stderr or b"").decode(errors="replace") if isinstance(e.stderr, bytes) else (e.stderr or ""))
        return -1, out + f"\n[mcp] TIMEOUT after {timeout}s", time.time() - t0
    except FileNotFoundError as e:
        return -1, f"[mcp] cannot run {cmd[0]}: {e}", time.time() - t0


def tail(text, n=6000):
    return text if len(text) <= n else "...[truncated]...\n" + text[-n:]


# ---------------------------------------------------------------------------
def tool_status(_args):
    bins = {}
    for name in ("blackplayer", "blackplayer.exe", "blackeditor", "blackcook"):
        p = ROOT / "bin" / name
        bins[name] = {"exists": p.is_file(), "sha256_12": sha256_short(p)}
    pj_path = ROOT / "projects" / "glasshouse" / "black.project.json"
    pj = {}
    if pj_path.is_file():
        try:
            pj = json.loads(pj_path.read_text(encoding="utf-8"))
        except Exception as e:
            pj = {"error": str(e)}
    projects = sorted(d.name for d in (ROOT / "projects").iterdir() if d.is_dir()) \
        if (ROOT / "projects").is_dir() else []
    return {"root": str(ROOT), "binaries": bins, "projects": projects,
            "glasshouse": {k: pj.get(k) for k in ("name", "version", "startLevel", "scenes")}}


def tool_list_levels(_args):
    out = []
    for blevel in sorted(ROOT.glob("projects/*/content/levels/*.blevel")):
        out.append({"project": blevel.parents[2].name,
                    "level": f"levels/{blevel.name}",
                    "size": blevel.stat().st_size})
    return {"count": len(out), "levels": out}


def tool_list_scripts(_args):
    out = []
    for lua in sorted(ROOT.glob("projects/*/content/scripts/*.lua")):
        out.append({"project": lua.parents[2].name,
                    "script": f"scripts/{lua.name}",
                    "size": lua.stat().st_size})
    return {"count": len(out), "scripts": out}


def tool_api_search(args):
    query = (args.get("query") or "").strip()
    if not query:
        raise ValueError("query is required")
    q = query.lower()
    hits = []
    src = ROOT / "src" / "runtime"
    files = sorted(src.glob("*.cpp")) + sorted(src.glob("*.h")) if src.is_dir() else []
    for f in files:
        try:
            lines = f.read_text(encoding="utf-8", errors="ignore").splitlines()
        except OSError:
            continue
        for i, line in enumerate(lines, 1):
            if q in line.lower():
                hits.append(f"{f.name}:{i}: {line.strip()[:200]}")
        if len(hits) >= 200:
            break
    return {"query": query, "count": len(hits), "hits": hits[:200]}


def tool_run_level(args):
    level = args.get("level")
    if not level:
        raise ValueError("level is required (e.g. levels/shoe_test.blevel)")
    project = ROOT / args.get("project", "projects/glasshouse")
    if not project.is_absolute():
        project = ROOT / args.get("project", "projects/glasshouse")
    player = ROOT / "bin" / "blackplayer"
    if not player.is_file():
        raise ValueError(f"player binary missing: {player}")
    cmd = [str(player), "--level", level]
    for flag, key in (("--frames", "frames"), ("--step", "step"), ("--size", "size"),
                      ("--eye", "eye"), ("--sim", "sim")):
        if args.get(key) is not None:
            cmd += [flag, str(args[key])]
    shot = args.get("shot")
    if shot:
        sp = Path(shot)
        if not sp.is_absolute():
            sp = ROOT / shot
        cmd += ["--shot", str(sp)]
    timeout = int(args.get("timeout", 300))
    timeout = max(10, min(timeout, 1800))
    rc, out, secs = run(cmd, cwd=str(project), timeout=timeout)
    result = {"exitCode": rc, "seconds": round(secs, 1), "command": " ".join(cmd),
              "outputTail": tail(out)}
    if shot:
        result["shot"] = str(sp)
        result["shotExists"] = sp.is_file()
        if sp.is_file():
            result["shotSha256_12"] = sha256_short(sp)
    return result


def tool_package(args):
    target = args.get("target", "linux")
    if target not in ("windows", "linux", "macos"):
        raise ValueError(f"bad target {target!r}")
    cmd = [sys.executable, str(ROOT / "tools" / "package_game.py"),
           "--project", args.get("project", "projects/glasshouse"),
           "--target", target]
    out_dir = args.get("out")
    if out_dir:
        cmd += ["--out", out_dir]
    if args.get("player"):
        cmd += ["--player", str(args["player"])]
    rc, out, secs = run(cmd, cwd=str(ROOT), timeout=int(args.get("timeout", 600)))
    return {"exitCode": rc, "seconds": round(secs, 1), "outputTail": tail(out, 3000)}


def tool_verify_package(args):
    pkg = args.get("dir")
    if not pkg:
        raise ValueError("dir is required")
    p = Path(pkg)
    if not p.is_absolute():
        p = ROOT / pkg
    rc, out, _ = run([sys.executable, str(ROOT / "tools" / "package_game.py"), "--verify", str(p)],
                     cwd=str(ROOT), timeout=300)
    return {"exitCode": rc, "dir": str(p), "outputTail": tail(out, 2000)}


def tool_ci_plan(args):
    changed = args.get("changed") or []
    cmd = [sys.executable, str(ROOT / "tools" / "ci_plan.py")] + [str(c) for c in changed]
    rc, out, _ = run(cmd, cwd=str(ROOT), timeout=60)
    try:
        parsed = json.loads(out)
    except Exception:
        parsed = {"raw": tail(out, 2000)}
    return {"exitCode": rc, "plan": parsed}


def tool_run_ci(args):
    env_extra = {}
    lanes = args.get("lanes")
    cmd = [str(ROOT / "tools" / "ci.sh")]
    if args.get("skipBuild"):
        cmd.append("--skip-build")
    if lanes:
        env_extra["BLACK_CI_LANES"] = ",".join(lanes) if isinstance(lanes, list) else str(lanes)
    old = os.environ.get("BLACK_CI_LANES")
    if lanes:
        os.environ["BLACK_CI_LANES"] = env_extra["BLACK_CI_LANES"]
    try:
        rc, out, secs = run(cmd, cwd=str(ROOT), timeout=int(args.get("timeout", 1200)))
    finally:
        if lanes:
            if old is None:
                os.environ.pop("BLACK_CI_LANES", None)
            else:
                os.environ["BLACK_CI_LANES"] = old
    summary = [l for l in out.splitlines() if "[ci]" in l][-30:]
    return {"exitCode": rc, "seconds": round(secs, 1), "summary": summary,
            "outputTail": tail(out, 3000)}


# ---------------------------------------------------------------------------
# Scene / project tools (file-based: they edit .blevel JSON and drive the
# cookers/player exactly like the editor does on disk; there is no live
# editor IPC, so mutations apply to the level files themselves).
COMPONENT_NAMES = ["Mesh", "Model Instance", "Animator", "Foot IK", "Attach to bone",
                   "Light", "Sky and sun", "Camera", "Rigid Body", "Character",
                   "Breakable Glass", "Script", "Cloth", "PCG Building", "VFX Emitter",
                   "Video Screen", "Terrain", "Decal", "Spring Bones", "Hair Strands",
                   "NPC Brain", "Spline Path", "Fog Volume", "Ocean", "Post Volume",
                   "Nav Agent", "Ragdoll", "Morph Targets", "Timeline", "Joint", "Sprite", "Sprite Animator"]  # mirror componentName() in src/runtime/world.cpp


def _project_path(project):
    p = Path(project or "glasshouse")
    if p.is_absolute():
        return p
    if p.parts and p.parts[0] == "projects":
        return ROOT / p
    return ROOT / "projects" / p


def _level_rel(level):
    l = str(level).replace("\\", "/")
    if l.startswith("content/"):
        l = l[len("content/"):]
    if l.startswith("levels/"):
        l = l[len("levels/"):]
    if not l.endswith(".blevel"):
        l += ".blevel"
    return l


def _load_level(project, level):
    if not level:
        raise ValueError("level is required (e.g. levels/shoe_test.blevel)")
    path = _project_path(project) / "content" / "levels" / _level_rel(level)
    if not path.is_file():
        raise ValueError(f"level not found: {path}")
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict) or not isinstance(data.get("entities"), list):
        raise ValueError(f"{path} is not a .blevel (no entities list)")
    return path, data


def _save_level(path, data):
    tmp = path.with_suffix(".blevel.tmp")
    tmp.write_text(json.dumps(data, indent=1), encoding="utf-8")
    tmp.replace(path)


def _level_label(path):
    try:
        return str(path.relative_to(ROOT))
    except ValueError:
        return str(path)


def _find_entity(data, name=None, eid=None):
    for e in data["entities"]:
        if eid is not None and e.get("id") == eid:
            return e
        if name is not None and e.get("name") == name:
            return e
    return None


def _require_entity(data, args):
    e = _find_entity(data, args.get("entity") or args.get("name"), args.get("id"))
    if e is None:
        raise ValueError("entity not found (pass entity name or id)")
    return e


def _resolve_parent(data, parent):
    if parent is None:
        return 0
    pe = _find_entity(data, name=parent) if isinstance(parent, str) else _find_entity(data, eid=parent)
    if pe is None:
        raise ValueError(f"parent not found: {parent!r}")
    return pe.get("id")


def _ent_summary(e):
    return {"id": e.get("id"), "name": e.get("name"), "parent": e.get("parent", 0),
            "pos": e.get("pos"), "rot": e.get("rot"), "scale": e.get("scale"),
            "components": sorted((e.get("components") or {}).keys())}


def _subtree_ids(data, root_id):
    children = {}
    for e in data["entities"]:
        children.setdefault(e.get("parent", 0), []).append(e.get("id"))
    ids, frontier = [root_id], [root_id]
    while frontier:
        cur = frontier.pop()
        for c in children.get(cur, []):
            ids.append(c)
            frontier.append(c)
    return ids


def _vec3_arg(v, what):
    if not isinstance(v, (list, tuple)) or len(v) != 3 or not all(isinstance(x, (int, float)) for x in v):
        raise ValueError(f"{what} must be [x, y, z] numbers")
    return list(v)


def tool_level_info(args):
    path, data = _load_level(args.get("project"), args.get("level"))
    hist = {}
    for e in data["entities"]:
        for c in (e.get("components") or {}):
            hist[c] = hist.get(c, 0) + 1
    return {"level": _level_label(path), "version": data.get("version"),
            "entities": len(data["entities"]), "components": hist,
            "names": [e.get("name") for e in data["entities"]]}


def tool_level_list_entities(args):
    _path, data = _load_level(args.get("project"), args.get("level"))
    comp = args.get("component")
    out = [_ent_summary(e) for e in data["entities"]
           if not comp or comp in (e.get("components") or {})]
    return {"count": len(out), "truncated": len(out) > 2000, "entities": out[:2000]}


def tool_level_get_entity(args):
    _path, data = _load_level(args.get("project"), args.get("level"))
    return {"entity": _require_entity(data, args)}


def tool_level_add_entity(args):
    path, data = _load_level(args.get("project"), args.get("level"))
    name = args.get("name")
    if not name:
        raise ValueError("name is required")
    if _find_entity(data, name=name):
        raise ValueError(f"entity {name!r} already exists")
    parent = _resolve_parent(data, args.get("parent"))
    e = {"id": max([x.get("id", 0) for x in data["entities"]], default=0) + 1, "name": name}
    if parent:
        e["parent"] = parent
    for k in ("pos", "rot", "scale"):
        if args.get(k) is not None:
            e[k] = _vec3_arg(args[k], k)
    comps = args.get("components") or {}
    if not isinstance(comps, dict):
        raise ValueError("components must be an object")
    if comps:
        e["components"] = comps
    data["entities"].append(e)
    _save_level(path, data)
    return {"level": _level_label(path), "added": _ent_summary(e)}


def tool_level_remove_entity(args):
    path, data = _load_level(args.get("project"), args.get("level"))
    e = _require_entity(data, args)
    ids = set(_subtree_ids(data, e.get("id")))
    removed = [x.get("name") for x in data["entities"] if x.get("id") in ids]
    data["entities"] = [x for x in data["entities"] if x.get("id") not in ids]
    _save_level(path, data)
    return {"level": _level_label(path), "removed": removed}


def tool_level_set_transform(args):
    path, data = _load_level(args.get("project"), args.get("level"))
    e = _require_entity(data, args)
    for k in ("pos", "rot", "scale"):
        if args.get(k) is not None:
            e[k] = _vec3_arg(args[k], k)
    _save_level(path, data)
    return {"level": _level_label(path), "entity": _ent_summary(e)}


def _check_component(name):
    if name not in COMPONENT_NAMES:
        raise ValueError(f"unknown component {name!r}; known: {', '.join(COMPONENT_NAMES)}")


def tool_level_add_component(args):
    path, data = _load_level(args.get("project"), args.get("level"))
    e = _require_entity(data, args)
    comp = args.get("component")
    _check_component(comp)
    fields = args.get("fields") or {}
    if not isinstance(fields, dict):
        raise ValueError("fields must be an object")
    e.setdefault("components", {})[comp] = fields
    _save_level(path, data)
    return {"level": _level_label(path), "entity": _ent_summary(e)}


def tool_level_set_component_field(args):
    path, data = _load_level(args.get("project"), args.get("level"))
    e = _require_entity(data, args)
    comp = args.get("component")
    _check_component(comp)
    field = args.get("field")
    if not field:
        raise ValueError("field is required")
    comps = e.setdefault("components", {})
    if comp not in comps:
        if not args.get("create", True):
            raise ValueError(f"entity has no {comp!r} component (pass create=true or add it first)")
        comps[comp] = {}
    comps[comp][field] = args.get("value")
    _save_level(path, data)
    return {"level": _level_label(path), "entity": _ent_summary(e)}


def tool_level_remove_component(args):
    path, data = _load_level(args.get("project"), args.get("level"))
    e = _require_entity(data, args)
    comp = args.get("component")
    comps = e.get("components") or {}
    if comp not in comps:
        raise ValueError(f"entity has no {comp!r} component")
    del comps[comp]
    _save_level(path, data)
    return {"level": _level_label(path), "entity": _ent_summary(e)}


def tool_level_duplicate_entity(args):
    path, data = _load_level(args.get("project"), args.get("level"))
    src = _require_entity(data, args)
    ids = _subtree_ids(data, src.get("id"))
    by_id = {e.get("id"): e for e in data["entities"]}
    new_name = args.get("newName")
    if new_name and _find_entity(data, name=new_name):
        raise ValueError(f"entity {new_name!r} already exists")
    parent = _resolve_parent(data, args.get("parent")) if args.get("parent") is not None else src.get("parent", 0)
    next_id = max([x.get("id", 0) for x in data["entities"]], default=0) + 1
    idmap, clones = {}, []
    for old_id in ids:
        idmap[old_id] = next_id
        next_id += 1
    for old_id in ids:
        c = copy.deepcopy(by_id[old_id])
        c["id"] = idmap[old_id]
        if old_id == src.get("id"):
            c["parent"] = parent
            if new_name:
                c["name"] = new_name
            else:
                base, n = src.get("name", "Entity") + " copy", 2
                cand = base
                while _find_entity(data, name=cand) or any(x.get("name") == cand for x in clones):
                    cand = f"{base} {n}"
                    n += 1
                c["name"] = cand
        else:
            c["parent"] = idmap.get(c.get("parent", 0), parent)
        clones.append(c)
    data["entities"].extend(clones)
    _save_level(path, data)
    root = _find_entity(data, eid=idmap[src.get("id")])
    return {"level": _level_label(path), "duplicated": _ent_summary(root), "count": len(clones)}


def tool_level_rename_entity(args):
    path, data = _load_level(args.get("project"), args.get("level"))
    e = _require_entity(data, args)
    new_name = args.get("newName") or args.get("name")
    if not new_name:
        raise ValueError("newName is required")
    clash = _find_entity(data, name=new_name)
    if clash is not None and clash is not e:
        raise ValueError(f"entity {new_name!r} already exists")
    e["name"] = new_name
    _save_level(path, data)
    return {"level": _level_label(path), "entity": _ent_summary(e)}


def tool_level_validate(args):
    proj = _project_path(args.get("project"))
    path, data = _load_level(args.get("project"), args.get("level"))
    errors, warnings = [], []
    ids = [e.get("id") for e in data["entities"] if e.get("id") is not None]
    if len(ids) != len(set(ids)):
        errors.append("duplicate entity ids")
    idset = set(ids)
    seen_names = set()
    for e in data["entities"]:
        nm = e.get("name", "?")
        if nm in seen_names:
            warnings.append(f"duplicate entity name {nm!r}")
        seen_names.add(nm)
        pid = e.get("parent", 0)
        if pid and pid not in idset:
            errors.append(f"{nm}: parent id {pid} not in level")
        comps = e.get("components") or {}
        for cname, cdata in comps.items():
            if cname not in COMPONENT_NAMES:
                warnings.append(f"{nm}: unknown component {cname!r} (kept only if a plugin provides it)")
            if cname == "Script":
                sp = (cdata or {}).get("Path", "")
                if sp and not (proj / "content" / sp).is_file():
                    warnings.append(f"{nm}: Script path not found: {sp}")
            if cname == "Model Instance":
                mp = (cdata or {}).get("Path", "")
                if mp and not (proj / "content" / mp).is_file():
                    warnings.append(f"{nm}: model path not found: {mp}")
    return {"level": _level_label(path), "entities": len(data["entities"]),
            "ok": not errors, "errors": errors, "warnings": warnings}


def tool_project_info(args):
    proj = _project_path(args.get("project"))
    pj_path = proj / "black.project.json"
    if not pj_path.is_file():
        raise ValueError(f"no black.project.json under {proj}")
    pj = json.loads(pj_path.read_text(encoding="utf-8"))
    levels = sorted(p.name for p in (proj / "content" / "levels").glob("*.blevel")) if (proj / "content" / "levels").is_dir() else []
    scripts = sorted(p.name for p in (proj / "content" / "scripts").glob("*.lua")) if (proj / "content" / "scripts").is_dir() else []
    return {"project": pj.get("name"), "path": str(proj), "info": pj,
            "levelCount": len(levels), "levels": levels,
            "scriptCount": len(scripts), "scripts": scripts}


def tool_assets_list(args):
    proj = _project_path(args.get("project"))
    root = proj / "content" / (args.get("dir") or "")
    ext = (args.get("ext") or "").lower()
    out, truncated = [], False
    if root.is_dir():
        for p in sorted(root.rglob("*")):
            if p.is_file() and (not ext or p.suffix.lower() == ext):
                out.append({"path": str(p.relative_to(proj / "content")), "size": p.stat().st_size})
                if len(out) >= 500:
                    truncated = True
                    break
    return {"count": len(out), "truncated": truncated, "assets": out}


def tool_script_info(args):
    proj = _project_path(args.get("project"))
    rel = args.get("script") or ""
    if rel.startswith("content/"):
        rel = rel[len("content/"):]
    if rel.startswith("scripts/"):
        rel = rel[len("scripts/"):]
    p = proj / "content" / "scripts" / rel
    if not p.is_file():
        raise ValueError(f"script not found: {p}")
    lines = p.read_text(encoding="utf-8", errors="ignore").splitlines()
    hooks = []
    hook_re = re.compile(r"\b(init|start|update|late|onEnable|onDisable|onDestroy|fixedUpdate|late_update)\s*(=|\()")
    for i, line in enumerate(lines, 1):
        m = hook_re.search(line)
        if m:
            hooks.append({"hook": m.group(1), "line": i})
    return {"script": f"scripts/{p.name}", "size": p.stat().st_size,
            "lines": len(lines), "hooks": hooks[:100]}


def tool_search_code(args):
    query = (args.get("query") or "").strip()
    if not query:
        raise ValueError("query is required")
    area = (args.get("area") or "all").lower()
    sensitive = bool(args.get("caseSensitive"))
    needle = query if sensitive else query.lower()
    roots = []
    if area in ("src", "all"):
        roots.append(ROOT / "src")
    if area in ("project", "all"):
        roots.append(_project_path(args.get("project")) / "content" / "scripts")
    hits = []
    for base in roots:
        if not base.is_dir():
            continue
        for f in sorted(base.rglob("*")):
            if f.suffix.lower() not in (".cpp", ".h", ".lua", ".inl"):
                continue
            try:
                lines = f.read_text(encoding="utf-8", errors="ignore").splitlines()
            except OSError:
                continue
            for i, line in enumerate(lines, 1):
                hay = line if sensitive else line.lower()
                if needle in hay:
                    try:
                        label = str(f.relative_to(ROOT))
                    except ValueError:
                        label = str(f)
                    hits.append(f"{label}:{i}: {line.strip()[:200]}")
                    if len(hits) >= 200:
                        return {"query": query, "count": len(hits), "hits": hits}
    return {"query": query, "count": len(hits), "hits": hits}


def _cook_bin():
    p = ROOT / "bin" / "blackcook"
    if not p.is_file():
        raise ValueError(f"blackcook binary missing: {p} (build it first)")
    return str(p)


def _abs_path(p):
    q = Path(p)
    return q if q.is_absolute() else ROOT / q


def tool_cook_model(args):
    if not args.get("input") or not args.get("output"):
        raise ValueError("input and output are required")
    cmd = [_cook_bin(), "model", str(_abs_path(args["input"])), str(_abs_path(args["output"]))]
    for extra in args.get("extra") or []:
        cmd.append(str(extra))
    rc, out, secs = run(cmd, cwd=str(ROOT), timeout=int(args.get("timeout", 600)))
    op = _abs_path(args["output"])
    return {"exitCode": rc, "seconds": round(secs, 1), "command": " ".join(cmd),
            "outputTail": tail(out, 2000), "outputExists": op.is_file(),
            "outputSize": op.stat().st_size if op.is_file() else None}


def tool_cook_texture(args):
    if not args.get("input") or not args.get("output") or not args.get("mode"):
        raise ValueError("input, output and mode (col|nrm|orm) are required")
    cmd = [_cook_bin(), "texture", str(_abs_path(args["input"])), str(_abs_path(args["output"])), str(args["mode"])]
    if args.get("size") is not None:
        cmd.append(str(args["size"]))
    rc, out, secs = run(cmd, cwd=str(ROOT), timeout=int(args.get("timeout", 600)))
    op = _abs_path(args["output"])
    return {"exitCode": rc, "seconds": round(secs, 1), "command": " ".join(cmd),
            "outputTail": tail(out, 2000), "outputExists": op.is_file(),
            "outputSize": op.stat().st_size if op.is_file() else None}


def tool_cook_atlas(args):
    inputs = args.get("inputs") or args.get("input")
    if isinstance(inputs, str):
        inputs = [inputs]
    if not inputs or not args.get("output"):
        raise ValueError("inputs (list of png paths) and output (.btex) are required")
    proj = _project_path(args["project"]) if args.get("project") else None
    if proj:
        cmd = [_cook_bin(), "atlas", str(args["output"])] + [str(p) for p in inputs]
        cwd = str(proj / "content")
    else:
        cmd = [_cook_bin(), "atlas", str(_abs_path(args["output"]))] + [str(_abs_path(p)) for p in inputs]
        cwd = str(ROOT)
    if args.get("pad") is not None:
        cmd += ["--pad", str(args["pad"])]
    if args.get("size") is not None:
        cmd += ["--size", str(args["size"])]
    rc, out, secs = run(cmd, cwd=cwd, timeout=int(args.get("timeout", 300)))
    op = _abs_path(args["output"]) if not proj else proj / "content" / str(args["output"])
    man = op.with_suffix(".bspr") if op.suffix == ".btex" else Path(str(op) + ".bspr")
    return {"exitCode": rc, "seconds": round(secs, 1), "command": " ".join(cmd), "outputTail": tail(out, 2000),
            "outputExists": op.is_file(), "outputSize": op.stat().st_size if op.is_file() else None,
            "manifest": str(man) if man.is_file() else None}


def tool_cook_aseprite(args):
    if not args.get("input") or not args.get("output"):
        raise ValueError("input (.json/.aseprite) and output (.btex) are required")
    proj = _project_path(args["project"]) if args.get("project") else None
    if proj:
        cmd = [_cook_bin(), "aseprite", str(args["input"]), str(args["output"])]
        cwd = str(proj / "content")
        op = proj / "content" / str(args["output"])
    else:
        cmd = [_cook_bin(), "aseprite", str(_abs_path(args["input"])), str(_abs_path(args["output"]))]
        cwd = str(ROOT)
        op = _abs_path(args["output"])
    if args.get("pad") is not None:
        cmd += ["--pad", str(args["pad"])]
    if args.get("size") is not None:
        cmd += ["--size", str(args["size"])]
    if args.get("normals"):
        cmd += ["--normals"]
    if args.get("nrmStrength") is not None:
        cmd += ["--nrm-strength", str(args["nrmStrength"])]
    rc, out, secs = run(cmd, cwd=cwd, timeout=int(args.get("timeout", 300)))
    man = op.with_suffix(".bspr") if op.suffix == ".btex" else Path(str(op) + ".bspr")
    nrm = op.with_name(op.stem + "_n.btex") if op.suffix == ".btex" else Path(str(op) + "_n.btex")
    return {"exitCode": rc, "seconds": round(secs, 1), "command": " ".join(cmd), "outputTail": tail(out, 2000),
            "outputExists": op.is_file(), "outputSize": op.stat().st_size if op.is_file() else None,
            "manifest": str(man) if man.is_file() else None,
            "normals": str(nrm) if nrm.is_file() else None}


def tool_check_normals(args):
    files = args.get("files") or args.get("file")
    if isinstance(files, str):
        files = [files]
    if not files:
        raise ValueError("files (list of .png/.btex paths) is required")
    proj = _project_path(args["project"]) if args.get("project") else None
    def resolve(p):
        q = Path(str(p))
        if q.is_absolute():
            return str(q)
        if proj:
            for base in (proj / "content" / q, proj / q):
                if base.is_file():
                    return str(base)
            return str(proj / "content" / q)
        return str(_abs_path(str(p)))
    cmd = [_cook_bin(), "check", "--normals"] + [resolve(p) for p in files]
    rc, out, secs = run(cmd, cwd=str(ROOT), timeout=int(args.get("timeout", 120)))
    return {"exitCode": rc, "seconds": round(secs, 1), "command": " ".join(cmd),
            "outputTail": tail(out, 2000), "files": [str(p) for p in files], "ok": rc == 0}


def tool_cook_tileset(args):
    if not args.get("input") or not args.get("output"):
        raise ValueError("input (png) and output (.btex) are required")
    proj = _project_path(args["project"]) if args.get("project") else None
    if proj:
        cmd = [_cook_bin(), "tileset", str(args["input"]), str(args["output"])]
        cwd = str(proj / "content")
        op = proj / "content" / str(args["output"])
    else:
        cmd = [_cook_bin(), "tileset", str(_abs_path(args["input"])), str(_abs_path(args["output"]))]
        cwd = str(ROOT)
        op = _abs_path(args["output"])
    if args.get("tile"):
        cmd += ["--tile", str(args["tile"])]
    if args.get("margin") is not None:
        cmd += ["--margin", str(args["margin"])]
    if args.get("spacing") is not None:
        cmd += ["--spacing", str(args["spacing"])]
    if args.get("solid"):
        cmd += ["--solid", str(args["solid"])]
    rc, out, secs = run(cmd, cwd=cwd, timeout=int(args.get("timeout", 300)))
    man = op.with_suffix(".btset") if op.suffix == ".btex" else Path(str(op) + ".btset")
    return {"exitCode": rc, "seconds": round(secs, 1), "command": " ".join(cmd), "outputTail": tail(out, 2000),
            "outputExists": op.is_file(), "outputSize": op.stat().st_size if op.is_file() else None,
            "manifest": str(man) if man.is_file() else None}


def tool_cook_tilemap(args):
    if not args.get("input") or not args.get("output"):
        raise ValueError("input (Tiled .json/.tmj) and output (.btile) are required")
    proj = _project_path(args["project"]) if args.get("project") else None
    if proj:
        cmd = [_cook_bin(), "tilemap", str(args["input"]), str(args["output"])]
        cwd = str(proj / "content")
        op = proj / "content" / str(args["output"])
    else:
        cmd = [_cook_bin(), "tilemap", str(_abs_path(args["input"])), str(_abs_path(args["output"]))]
        cwd = str(ROOT)
        op = _abs_path(args["output"])
    if args.get("layer") is not None:
        cmd += ["--layer", str(args["layer"])]
    if args.get("autotile"):
        cmd += ["--autotile", str(args["autotile"])]
    if args.get("base") is not None:
        cmd += ["--base", str(args["base"])]
    if args.get("rules"):
        cmd += ["--rules", str(args["rules"])]
    rc, out, secs = run(cmd, cwd=cwd, timeout=int(args.get("timeout", 300)))
    return {"exitCode": rc, "seconds": round(secs, 1), "command": " ".join(cmd), "outputTail": tail(out, 2000),
            "outputExists": op.is_file(), "outputSize": op.stat().st_size if op.is_file() else None}


def tool_cook_video(args):
    if not args.get("input") or not args.get("output"):
        raise ValueError("input and output are required")
    cmd = [_cook_bin(), "video", str(_abs_path(args["input"])), str(_abs_path(args["output"]))]
    if args.get("fps") is not None:
        cmd.append(str(args["fps"]))
        if args.get("maxWidth") is not None:
            cmd.append(str(args["maxWidth"]))
    rc, out, secs = run(cmd, cwd=str(ROOT), timeout=int(args.get("timeout", 900)))
    op = _abs_path(args["output"])
    wav = Path(str(op) + ".wav")
    return {"exitCode": rc, "seconds": round(secs, 1), "command": " ".join(cmd),
            "outputTail": tail(out, 2000), "outputExists": op.is_file(),
            "outputSize": op.stat().st_size if op.is_file() else None,
            "audioSidecar": str(wav) if wav.is_file() else None}


def tool_validate_level(args):
    level = args.get("level")
    if not level:
        raise ValueError("level is required")
    proj = _project_path(args.get("project"))
    player = ROOT / "bin" / "blackplayer"
    if not player.is_file():
        raise ValueError(f"player binary missing: {player}")
    cmd = [str(player), "--level", level, "--validate", "--frames", "3"]
    rc, out, secs = run(cmd, cwd=str(proj), timeout=int(args.get("timeout", 300)))
    return {"exitCode": rc, "ok": rc == 0, "seconds": round(secs, 1),
            "command": " ".join(cmd), "outputTail": tail(out)}


_GI_PROBE_LUA = '''local P = {}; local f = 0; local saved = false
function P:update(dt)
  f = f + 1
  if f % 10 ~= 0 or saved then return end
  local s = gfx.giStats()
  if s and s.ready then
    print("GIREADY bakeMs=" .. tostring(s.bakeMs) .. " probes=" .. tostring(s.probes) .. " tris=" .. tostring(s.tris))
    saved = true
    print("GISAVE ok=" .. tostring(gfx.giSave()))
    game.quit()
  end
end
return P
'''


def tool_bake_gi(args):
    # Bake indirect lighting for a level via a temporary probe level+script,
    # saving <level>.blevel.gi next to the level (same file the editor writes).
    proj = _project_path(args.get("project"))
    lpath, data = _load_level(args.get("project"), args.get("level"))
    player = ROOT / "bin" / "blackplayer"
    if not player.is_file():
        raise ValueError(f"player binary missing: {player}")
    tmp_level = proj / "content" / "levels" / "_mcp_gi_tmp.blevel"
    tmp_gi = proj / "content" / "levels" / "_mcp_gi_tmp.blevel.gi"
    tmp_nav = proj / "content" / "levels" / "_mcp_gi_tmp.blevel.navmesh"
    probe = proj / "content" / "scripts" / "_mcp_gi_probe.lua"
    target_gi = lpath.with_name(lpath.name + ".gi")
    data = copy.deepcopy(data)
    data["entities"].append({"name": "_McpGiProbe", "components": {"Script": {"Path": "scripts/_mcp_gi_probe.lua"}}})
    frames = int(args.get("frames", 600))
    timeout = int(args.get("timeout", 300))
    try:
        probe.write_text(_GI_PROBE_LUA, encoding="utf-8")
        tmp_level.write_text(json.dumps(data), encoding="utf-8")
        cmd = [str(player), "--level", "levels/_mcp_gi_tmp.blevel", "--frames", str(frames)]
        rc, out, secs = run(cmd, cwd=str(proj), timeout=timeout)
        ready = re.search(r"GIREADY bakeMs=([\d.]+) probes=([\d.]+) tris=([\d.]+)", out)
        saved = "GISAVE ok=true" in out
        result = {"exitCode": rc, "seconds": round(secs, 1), "baked": bool(ready), "saved": saved}
        if ready:
            result.update({"bakeMs": float(ready.group(1)), "probes": int(float(ready.group(2))), "tris": int(float(ready.group(3)))})
        if saved and tmp_gi.is_file():
            tmp_gi.replace(target_gi)
            result.update({"giPath": _level_label(target_gi), "giSize": target_gi.stat().st_size})
        result["outputTail"] = tail(out, 2500)
        return result
    finally:
        for p in (tmp_level, tmp_gi, tmp_nav, probe):
            try:
                p.unlink()
            except OSError:
                pass


def tool_build(args):
    build_dir = None
    for cand in (os.environ.get("BLACKENGINE_BUILD_DIR"), str(Path.home() / "build" / "desktop"),
                 str(ROOT / "build" / "desktop"), str(ROOT / "build")):
        if cand and (Path(cand) / "CMakeCache.txt").is_file():
            build_dir = cand
            break
    if not build_dir:
        raise ValueError("no CMake build dir found (set BLACKENGINE_BUILD_DIR; see tools/build.sh)")
    cmd = ["cmake", "--build", build_dir, "-j2"]
    if args.get("target"):
        cmd += ["--target", str(args["target"])]
    rc, out, secs = run(cmd, cwd=str(ROOT), timeout=int(args.get("timeout", 1800)))
    return {"exitCode": rc, "seconds": round(secs, 1), "buildDir": build_dir,
            "command": " ".join(cmd), "outputTail": tail(out, 4000)}


def tool_git_info(args):
    limit = max(1, min(int(args.get("limit", 10)), 100))

    def git(*a):
        rc, out, _s = run(["git", "-C", str(ROOT), *a], timeout=60)
        return rc, out

    rc1, status = git("status", "--porcelain")
    rc2, log = git("log", "--oneline", f"-{limit}")
    rc3, head = git("rev-parse", "HEAD")
    return {"head": head.strip() if rc3 == 0 else None,
            "status": [l for l in status.splitlines() if l.strip()],
            "log": [l for l in log.splitlines() if l.strip()]}


def call_tool(name, args):
    entry = TOOLS.get(name)
    if entry is None:
        raise ValueError(f"unknown tool {name!r}")
    return entry[2](args or {})


_STR = {"type": "string"}
_NUM = {"type": "number"}
_BOOL = {"type": "boolean"}
_OBJ = {"type": "object"}
_ARR = {"type": "array"}


def _schema(required=(), **props):
    return {"type": "object", "required": list(required), "properties": props}



TOOLS = {
    "blackengine_status": (
        "BlackEngine repo status: root, player/editor binaries (exists + sha256), projects, glasshouse project summary.",
        {"type": "object", "properties": {}}, tool_status),
    "blackengine_list_levels": (
        "List every .blevel level in projects/*/content/levels with size.",
        {"type": "object", "properties": {}}, tool_list_levels),
    "blackengine_list_scripts": (
        "List every Lua script in projects/*/content/scripts with size.",
        {"type": "object", "properties": {}}, tool_list_scripts),
    "blackengine_api_search": (
        "Search the engine Lua API registrations (src/runtime) for a substring, e.g. 'cloth' or 'weather.'.",
        {"type": "object", "required": ["query"],
         "properties": {"query": {"type": "string"}}}, tool_api_search),
    "blackengine_run_level": (
        "Run the player headlessly on a level (fixed-step frames, optional --shot screenshot). Returns exit code and output tail.",
        {"type": "object", "required": ["level"],
         "properties": {"level": {"type": "string"}, "project": {"type": "string"},
                        "frames": {"type": "number"}, "step": {"type": "number"},
                        "size": {"type": "string"}, "eye": {"type": "string"},
                        "sim": {"type": "number"}, "shot": {"type": "string"},
                        "timeout": {"type": "number"}}}, tool_run_level),
    "blackengine_package": (
        "Package a game with the prebuilt-player model (cook + manifest + player copy, fail-loud staging swap).",
        {"type": "object", "properties": {"target": {"type": "string", "enum": ["windows", "linux", "macos"]},
                                          "project": {"type": "string"}, "out": {"type": "string"},
                                          "player": {"type": "string"}}}, tool_package),
    "blackengine_verify_package": (
        "Verify a packaged dir against its content-manifest.json (re-hash every file).",
        {"type": "object", "required": ["dir"], "properties": {"dir": {"type": "string"}}},
        tool_verify_package),
    "blackengine_ci_plan": (
        "Compute which CI lanes are worth running for a list of changed files.",
        {"type": "object", "properties": {"changed": {"type": "array", "items": {"type": "string"}}}},
        tool_ci_plan),
    "blackengine_run_ci": (
        "Run tools/ci.sh (optionally restricted to lanes / skipping the build). Long-running; returns the [ci] summary lines.",
        {"type": "object", "properties": {"lanes": {"type": "array", "items": {"type": "string"}},
                                          "skipBuild": {"type": "boolean"},
                                          "timeout": {"type": "number"}}}, tool_run_ci),
    "blackengine_level_info": (
        "Summarize a .blevel: entity count, component histogram, entity names. Level is a content-relative path like levels/foo.blevel.",
        _schema(["level"], project=_STR, level=_STR), tool_level_info),
    "blackengine_level_list_entities": (
        "List entities in a level (id/name/parent/transform/component names), optionally filtered to one component.",
        _schema(["level"], project=_STR, level=_STR, component=_STR), tool_level_list_entities),
    "blackengine_level_get_entity": (
        "Get one entity's full JSON from a level by name (entity) or id.",
        _schema(["level"], project=_STR, level=_STR, entity=_STR, id=_NUM), tool_level_get_entity),
    "blackengine_level_add_entity": (
        "Add an entity to a level file (unique name; pos/rot/scale triples; parent by name or id; components object). Writes the .blevel atomically.",
        _schema(["level", "name"], project=_STR, level=_STR, name=_STR, pos=_ARR, rot=_ARR, scale=_ARR,
                parent={"type": ["string", "number"]}, components=_OBJ), tool_level_add_entity),
    "blackengine_level_remove_entity": (
        "Remove an entity and its children from a level file.",
        _schema(["level"], project=_STR, level=_STR, entity=_STR, id=_NUM), tool_level_remove_entity),
    "blackengine_level_set_transform": (
        "Set pos/rot/scale ([x,y,z]) of an entity in a level file.",
        _schema(["level"], project=_STR, level=_STR, entity=_STR, id=_NUM, pos=_ARR, rot=_ARR, scale=_ARR), tool_level_set_transform),
    "blackengine_level_add_component": (
        "Add a component (by its editor name, e.g. 'Rigid Body') with optional fields object to an entity.",
        _schema(["level", "component"], project=_STR, level=_STR, entity=_STR, id=_NUM, component=_STR, fields=_OBJ), tool_level_add_component),
    "blackengine_level_set_component_field": (
        "Set one visitor field on an entity's component (creates the component with defaults when missing and create is not false).",
        _schema(["level", "component", "field"], project=_STR, level=_STR, entity=_STR, id=_NUM, component=_STR, field=_STR, value={}, create=_BOOL), tool_level_set_component_field),
    "blackengine_level_remove_component": (
        "Remove a component from an entity in a level file.",
        _schema(["level", "component"], project=_STR, level=_STR, entity=_STR, id=_NUM, component=_STR), tool_level_remove_component),
    "blackengine_level_duplicate_entity": (
        "Deep-copy an entity subtree with fresh ids (newName optional; parent by name/id or inherits).",
        _schema(["level"], project=_STR, level=_STR, entity=_STR, id=_NUM, newName=_STR,
                parent={"type": ["string", "number"]}), tool_level_duplicate_entity),
    "blackengine_level_rename_entity": (
        "Rename an entity in a level file (must stay unique).",
        _schema(["level", "newName"], project=_STR, level=_STR, entity=_STR, id=_NUM, newName=_STR), tool_level_rename_entity),
    "blackengine_level_validate": (
        "Structural validation of a level file: duplicate ids/names, dangling parents, unknown components, missing Script/Model files.",
        _schema(["level"], project=_STR, level=_STR), tool_level_validate),
    "blackengine_project_info": (
        "Parsed black.project.json plus level/script inventory for a project.",
        _schema([], project=_STR), tool_project_info),
    "blackengine_assets_list": (
        "List files under a project's content/ (optional subdir and extension filter), with sizes.",
        _schema([], project=_STR, dir=_STR, ext=_STR), tool_assets_list),
    "blackengine_script_info": (
        "Lua script summary: size, line count, lifecycle hooks found (init/start/update/late/on_*...).",
        _schema(["script"], project=_STR, script=_STR), tool_script_info),
    "blackengine_search_code": (
        "Substring search over engine src/ and/or project scripts (area: src|project|all).",
        _schema(["query"], query=_STR, area=_STR, project=_STR, caseSensitive=_BOOL), tool_search_code),
    "blackengine_cook_model": (
        "Run blackcook model (glTF/FBX/USD -> .bmdl); extra passes trailing cook args like --tris.",
        _schema(["input", "output"], input=_STR, output=_STR, extra=_ARR, timeout=_NUM), tool_cook_model),
    "blackengine_cook_texture": (
        "Run blackcook texture (png -> .btex/.ktx2) with mode col|nrm|orm and optional max size.",
        _schema(["input", "output", "mode"], input=_STR, output=_STR, mode=_STR, size=_NUM, timeout=_NUM), tool_cook_texture),
    "blackengine_cook_video": (
        "Run blackcook video (frames dir/GIF/MP4/WebM/... -> portable .bvid, wav sidecar for audio); video files need ffmpeg on PATH.",
        _schema(["input", "output"], input=_STR, output=_STR, fps=_NUM, maxWidth=_NUM, timeout=_NUM), tool_cook_video),
    "blackengine_cook_atlas": (
        "Run blackcook atlas: pack PNG frames into one texture plus a .bspr manifest (frames + auto clips by name prefix suffix). With project set, paths are content-relative and cook runs in the project dir.",
        _schema(["inputs", "output"], inputs=_ARR, input=_ARR, output=_STR, project=_STR, pad=_NUM, size=_NUM, timeout=_NUM), tool_cook_atlas),
    "blackengine_cook_aseprite": (
        "Run blackcook aseprite: Aseprite JSON export or binary .aseprite -> atlas .btex + .bspr manifest with tag clips (forward/reverse/ping-pong expanded); normals=true also writes a Sobel <name>_n.btex sibling. With project set, paths are content-relative.",
        _schema(["input", "output"], input=_STR, output=_STR, project=_STR, pad=_NUM, size=_NUM, normals=_BOOL, nrmStrength=_NUM, timeout=_NUM), tool_cook_aseprite),
    "blackengine_check_normals": (
        "Run blackcook check --normals on PNG/.btex files: validates tangent-space normal maps (unit length, +Z hemisphere, linear .btex); exitCode 0 = all pass.",
        _schema(["files"], files=_ARR, file=_STR, project=_STR, timeout=_NUM), tool_check_normals),
    "blackengine_cook_tileset": (
        "Run blackcook tileset: PNG sheet -> .btex + .btset manifest (tile size/margin/spacing, optional --solid local ids). With project set, paths are content-relative.",
        _schema(["input", "output"], input=_STR, output=_STR, project=_STR, tile=_STR, margin=_NUM, spacing=_NUM, solid=_STR, timeout=_NUM), tool_cook_tileset),
    "blackengine_cook_tilemap": (
        "Run blackcook tilemap: Tiled JSON map -> .btile (+ sibling tileset .btex/.btset from the embedded image); optional --layer/--autotile/--base/--rules. With project set, paths are content-relative.",
        _schema(["input", "output"], input=_STR, output=_STR, project=_STR, layer=_NUM, autotile=_STR, base=_NUM, rules=_STR, timeout=_NUM), tool_cook_tilemap),
    "blackengine_validate_level": (
        "Smoke-load a level in the player (--validate --frames 3); ok when the process exits 0.",
        _schema(["level"], project=_STR, level=_STR, timeout=_NUM), tool_validate_level),
    "blackengine_bake_gi": (
        "Bake indirect lighting for a level headlessly and save <level>.blevel.gi next to it (temp probe level, cleaned up).",
        _schema(["level"], project=_STR, level=_STR, frames=_NUM, timeout=_NUM), tool_bake_gi),
    "blackengine_build": (
        "Build the engine (cmake --build) in the configured build dir; optional target name. Long-running.",
        _schema([], target=_STR, timeout=_NUM), tool_build),
    "blackengine_git_info": (
        "Read-only git state of the repo: HEAD, short status, recent log.",
        _schema([], limit=_NUM), tool_git_info),
}


def handle(msg):
    """Returns response dict or None for notifications."""
    method = msg.get("method", "")
    mid = msg.get("id")
    params = msg.get("params") or {}
    if mid is None:  # notification
        return None

    def ok(result):
        return {"jsonrpc": "2.0", "id": mid, "result": result}

    def err(code, message):
        return {"jsonrpc": "2.0", "id": mid, "error": {"code": code, "message": message}}

    if method == "initialize":
        client_pv = params.get("protocolVersion") or PROTOCOL_VERSION
        return ok({"protocolVersion": client_pv,
                   "capabilities": {"tools": {}},
                   "serverInfo": {"name": "blackengine", "version": "1.0"}})
    if method == "ping":
        return ok({})
    if method == "tools/list":
        return ok({"tools": [{"name": n, "description": d, "inputSchema": s}
                             for n, (d, s, _f) in TOOLS.items()]})
    if method == "tools/call":
        name = params.get("name", "")
        args = params.get("arguments") or {}
        entry = TOOLS.get(name)
        if entry is None:
            return err(-32602, f"unknown tool {name!r}")
        try:
            result = call_tool(name, args)
            return ok({"content": [{"type": "text", "text": json.dumps(result, indent=1)}],
                       "isError": False})
        except Exception as e:
            return ok({"content": [{"type": "text", "text": f"{type(e).__name__}: {e}"}],
                       "isError": True})
    return err(-32601, f"method not found: {method}")


def serve():
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            msg = json.loads(line)
        except Exception as e:
            print(f"[mcp] bad json: {e}", file=sys.stderr)
            continue
        resp = handle(msg)
        if resp is not None:
            sys.stdout.write(json.dumps(resp) + "\n")
            sys.stdout.flush()


def self_test():
    proc = subprocess.Popen([sys.executable, str(Path(__file__).resolve())],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, text=True, cwd=str(ROOT))
    try:
        def call(mid, method, params=None):
            proc.stdin.write(json.dumps({"jsonrpc": "2.0", "id": mid, "method": method,
                                         "params": params or {}}) + "\n")
            proc.stdin.flush()
            return json.loads(proc.stdout.readline())

        r = call(1, "initialize", {"protocolVersion": PROTOCOL_VERSION})
        assert r["result"]["serverInfo"]["name"] == "blackengine", r
        proc.stdin.write(json.dumps({"jsonrpc": "2.0", "method": "notifications/initialized"}) + "\n")
        proc.stdin.flush()
        r = call(2, "tools/list")
        names = {t["name"] for t in r["result"]["tools"]}
        need = {"blackengine_status", "blackengine_list_levels", "blackengine_api_search",
                "blackengine_run_level", "blackengine_package", "blackengine_verify_package",
                "blackengine_ci_plan", "blackengine_run_ci"}
        assert need <= names, f"missing tools: {need - names}"
        r = call(3, "tools/call", {"name": "blackengine_status", "arguments": {}})
        assert not r["result"]["isError"], r
        status = json.loads(r["result"]["content"][0]["text"])
        assert status["binaries"]["blackplayer"]["exists"], status
        r = call(4, "tools/call", {"name": "blackengine_list_levels", "arguments": {}})
        levels = json.loads(r["result"]["content"][0]["text"])
        assert levels["count"] > 0 and any("shoe" in l["level"] for l in levels["levels"]), levels
        r = call(5, "tools/call", {"name": "blackengine_api_search", "arguments": {"query": "cloth"}})
        api = json.loads(r["result"]["content"][0]["text"])
        assert api["count"] > 0, api
        r = call(6, "tools/call", {"name": "blackengine_ci_plan",
                                    "arguments": {"changed": ["src/runtime/cloth.cpp"]}})
        plan = json.loads(r["result"]["content"][0]["text"])["plan"]
        assert "shoetest" in plan["lanes"], plan
        r = call(7, "no/such/method")
        assert r.get("error", {}).get("code") == -32601, r
        # Batch R: new tools present + level ops on a scratch project
        need2 = {"blackengine_level_info", "blackengine_level_add_entity", "blackengine_level_validate",
                 "blackengine_bake_gi", "blackengine_cook_video", "blackengine_build", "blackengine_git_info", "blackengine_cook_atlas", "blackengine_cook_aseprite", "blackengine_check_normals", "blackengine_cook_tileset", "blackengine_cook_tilemap"}
        assert need2 <= names, f"missing Batch R tools: {need2 - names}"
        scratch = ROOT / "projects" / "_mcp_selftest"
        try:
            (scratch / "content" / "levels").mkdir(parents=True, exist_ok=True)
            (scratch / "content" / "scripts").mkdir(parents=True, exist_ok=True)
            (scratch / "content" / "levels" / "t.blevel").write_text(json.dumps(
                {"version": 1, "entities": [{"id": 1, "name": "Root", "components": {"Sky and sun": {}}}]}))
            def tcall(mid, name, arguments):
                r = call(mid, "tools/call", {"name": name, "arguments": arguments})
                assert not r["result"]["isError"], (name, r)
                return json.loads(r["result"]["content"][0]["text"])

            got = tcall(8, "blackengine_level_add_entity",
                        {"project": "projects/_mcp_selftest", "level": "levels/t.blevel", "name": "Box",
                         "pos": [0, 1, 0], "components": {"Mesh": {"Shape": "Box"}}})
            assert got["added"]["name"] == "Box" and got["added"]["components"] == ["Mesh"], got
            got = tcall(9, "blackengine_level_set_component_field",
                        {"project": "projects/_mcp_selftest", "level": "t", "entity": "Box",
                         "component": "Rigid Body", "field": "Mass", "value": 42})
            assert "Rigid Body" in got["entity"]["components"], got
            got = tcall(10, "blackengine_level_validate",
                        {"project": "projects/_mcp_selftest", "level": "levels/t.blevel"})
            assert got["ok"] and got["entities"] == 2, got
            got = tcall(11, "blackengine_level_duplicate_entity",
                        {"project": "projects/_mcp_selftest", "level": "levels/t.blevel", "entity": "Box"})
            assert got["count"] == 1 and got["duplicated"]["name"] == "Box copy", got
            got = tcall(12, "blackengine_level_remove_entity",
                        {"project": "projects/_mcp_selftest", "level": "levels/t.blevel", "entity": "Box copy"})
            assert got["removed"] == ["Box copy"], got
        finally:
            shutil.rmtree(scratch, ignore_errors=True)
        # --call CLI parity (jasperengine-editor call equivalent)
        cli = subprocess.run([sys.executable, str(Path(__file__).resolve()), "--call",
                              "blackengine_status", "{}"], capture_output=True, text=True, cwd=str(ROOT))
        assert cli.returncode == 0, cli.stderr
        assert json.loads(cli.stdout)["binaries"]["blackplayer"]["exists"], cli.stdout[:300]
        print("MCP_OK")
        return 0
    finally:
        try:
            proc.stdin.close()
        except Exception:
            pass
        try:
            proc.wait(timeout=10)
        except Exception:
            proc.kill()


if __name__ == "__main__":
    argv = sys.argv[1:]
    if "--self-test" in argv:
        try:
            sys.exit(self_test())
        except AssertionError as e:
            print(f"MCP_FAIL {e}")
            sys.exit(1)
    if "--list-tools" in argv:
        print(json.dumps([{"name": n, "description": d, "inputSchema": s}
                          for n, (d, s, _f) in TOOLS.items()], indent=1))
        sys.exit(0)
    if "--call" in argv:
        i = argv.index("--call")
        if i + 1 >= len(argv):
            print(json.dumps({"error": "usage: --call <tool> [json-args]"}))
            sys.exit(2)
        try:
            call_args = json.loads(argv[i + 2]) if i + 2 < len(argv) else {}
            print(json.dumps(call_tool(argv[i + 1], call_args), indent=1))
            sys.exit(0)
        except Exception as e:
            print(json.dumps({"error": f"{type(e).__name__}: {e}"}))
            sys.exit(1)
    serve()
