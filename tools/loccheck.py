#!/usr/bin/env python3
"""Localization coverage check for a Black Engine project.

Collects literal loc.t("KEY") / loc.t('KEY') keys from the project's Lua
scripts and cross-checks them against content/loc/<lang>.json tables:
  ERROR  key used in scripts but missing from the base language (en.json)
         -> the player would display the raw key. Exit code 1.
  WARN   key missing from a non-base language (en fallback covers it).
  INFO   key defined in en.json but never used by any script.
Dynamic keys (loc.t(variable)) are not collected; keep keys literal in scripts.

Usage: loccheck.py [project-dir]     (default: projects/glasshouse)
"""
import json
import os
import re
import sys

def main():
    proj = sys.argv[1] if len(sys.argv) > 1 else "projects/glasshouse"
    scripts_dir = os.path.join(proj, "content", "scripts")
    loc_dir = os.path.join(proj, "content", "loc")
    pat = re.compile(r"""loc\.t\(\s*(["'])(.*?)\1""")
    used = {}
    for root, _, files in os.walk(scripts_dir):
        for fn in sorted(files):
            if not fn.endswith(".lua"):
                continue
            text = open(os.path.join(root, fn), encoding="utf-8", errors="replace").read()
            for m in pat.finditer(text):
                used.setdefault(m.group(2), set()).add(fn)
    langs = {}
    if os.path.isdir(loc_dir):
        for fn in sorted(os.listdir(loc_dir)):
            if fn.endswith(".json"):
                try:
                    langs[fn[:-5]] = json.load(open(os.path.join(loc_dir, fn), encoding="utf-8"))
                except Exception as e:
                    print(f"[loccheck] ERROR cannot parse {fn}: {e}")
                    return 2
    if "en" not in langs:
        print("[loccheck] ERROR no base language content/loc/en.json")
        return 2
    base = langs["en"]
    errors = 0
    for key in sorted(used):
        if key not in base:
            errors += 1
            print(f"[loccheck] ERROR key '{key}' used in {sorted(used[key])} but missing from en.json")
    for lang in sorted(langs):
        if lang == "en":
            continue
        table = langs[lang]
        missing = [k for k in sorted(used) if k not in table]
        cov = (len(used) - len(missing)) * 100 // max(1, len(used))
        for key in missing:
            print(f"[loccheck] WARN key '{key}' missing from {lang}.json (en fallback)")
        print(f"[loccheck] {lang}: {cov}% of used keys translated ({len(used) - len(missing)}/{len(used)})")
    for key in sorted(base):
        if key not in used:
            print(f"[loccheck] INFO key '{key}' defined in en.json but not used by any script")
    print(f"[loccheck] {len(used)} keys used, en.json has {len(base)} keys, {errors} error(s)")
    return 1 if errors else 0

if __name__ == "__main__":
    sys.exit(main())
