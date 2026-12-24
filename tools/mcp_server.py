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

Run:  python3 tools/mcp_server.py            (speaks MCP on stdin/stdout)
Test: python3 tools/mcp_server.py --self-test

Env:  BLACKENGINE_ROOT  override repo root detection.
Security: local development tool. blackengine_run_level / _run_ci execute
binaries on this machine by design; do not expose this server to untrusted
clients as-is.
"""

import hashlib
import json
import os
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
            result = entry[2](args)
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
    if "--self-test" in sys.argv[1:]:
        try:
            sys.exit(self_test())
        except AssertionError as e:
            print(f"MCP_FAIL {e}")
            sys.exit(1)
    serve()
