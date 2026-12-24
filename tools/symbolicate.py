#!/usr/bin/env python3
"""Symbolicate a Black Engine crash report with addr2line.

Crash reports (saved/crashes/*.txt, written by src/runtime/crash.cpp) list
frames as:  /path/to/binary(+0xOFFSET) [0xLOADADDR]
addr2line wants file offsets, not ASLR load addresses, so this tool groups
frames by module, resolves each module's offsets against that module's file,
and prints function names (plus file:line when built with debug info; the
default desktop build has symbols but no line info, so functions resolve).

Usage: symbolicate.py <crash-file> [binary]
  binary overrides the engine binary path (default: taken from the report,
  else the repo's bin/blackplayer or bin/blackeditor).
"""
import os
import re
import shutil
import subprocess
import sys

FRAME = re.compile(r"^(\S+?)(?:\(([^)]*)\))?\s*\[(0x[0-9a-fA-F]+)\]\s*$")

def find_binary(frames, explicit):
    if explicit:
        return explicit
    names = [f[0] for f in frames if os.path.basename(f[0]) in ("blackplayer", "blackeditor")]
    if names:
        return names[0]
    here = os.path.dirname(os.path.abspath(__file__))
    for c in (os.path.join(here, "..", "bin", "blackplayer"),
              os.path.join(here, "..", "bin", "blackeditor"),
              "bin/blackplayer", "bin/blackeditor"):
        if os.path.isfile(c):
            return c
    return None

def resolve(binary, offsets):
    """addr2line batch: returns [(func, loc)] per offset, in order."""
    out = subprocess.run(["addr2line", "-e", binary, "-f", "-C"] + offsets,
                         capture_output=True, text=True)
    lines = out.stdout.splitlines()
    return [(lines[2 * i] if 2 * i < len(lines) else "?",
             lines[2 * i + 1] if 2 * i + 1 < len(lines) else "??:0")
            for i in range(len(offsets))]

def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    crash_path = sys.argv[1]
    text = open(crash_path, encoding="utf-8", errors="replace").read()
    frames = []   # (module_path, offset_str_or_None, load_addr, embedded_name)
    for line in text.splitlines():
        m = FRAME.match(line.strip())
        if not m:
            continue
        path, inside, addr = m.group(1), m.group(2) or "", m.group(3)
        off = None
        name = ""
        mm = re.search(r"\+\s*(0x[0-9a-fA-F]+)\s*$", inside)
        if mm:
            off = mm.group(1)
            name = inside[:mm.start()].strip()
        elif inside.startswith("0x"):
            off = inside
        frames.append((path, off, addr, name))
    print(f"[symbolicate] {crash_path}: {len(frames)} frames")
    if not frames:
        print("[symbolicate] no backtrace frames found in report")
        return 0
    # derive offsets for frames lacking them, per module: base = addr - off
    bases = {}
    for path, off, addr, _ in frames:
        if off:
            bases.setdefault(path, int(addr, 16) - int(off, 16))
    frames = [(p, o or (hex(int(a, 16) - bases[p]) if p in bases else None), a, n)
              for (p, o, a, n) in frames]
    engine_bin = find_binary(frames, sys.argv[2] if len(sys.argv) > 2 else None)
    if not shutil.which("addr2line"):
        print("[symbolicate] ERROR addr2line not found in PATH")
        return 1
    # group resolvable offsets by module file
    by_module = {}
    for idx, (path, off, addr, name) in enumerate(frames):
        if off:
            by_module.setdefault(path, []).append(idx)
    resolved = {}
    for path, idxs in by_module.items():
        target = path
        if os.path.basename(path) in ("blackplayer", "blackeditor") and engine_bin and os.path.isfile(engine_bin):
            target = engine_bin
        if not os.path.isfile(target):
            continue
        for idx, (func, loc) in zip(idxs, resolve(target, [frames[i][1] for i in idxs])):
            resolved[idx] = (func, loc)
    noted_no_line = False
    for idx, (path, off, addr, name) in enumerate(frames):
        func, loc = resolved.get(idx, (name or "?", "??:0"))
        extra = ""
        if loc.startswith("??") and not noted_no_line:
            extra = "  (no debug line info in binary)"
            noted_no_line = True
        print(f"  {idx:2d} {addr}  {func}  {loc}{extra}")
    if engine_bin:
        print(f"[symbolicate] engine binary: {engine_bin}")
    return 0

if __name__ == "__main__":
    sys.exit(main())
