#!/usr/bin/env python3
"""
ci_plan - diff-based CI lane planner for BlackEngine.

Given the set of changed files, print the JSON plan of CI lanes (step names
in tools/ci.sh) worth running. Rules are ordered prefix/suffix matches; the
first rule that fires for a path decides its lanes. Unknown paths fall back
to a safe default (build + systest + golden). An empty change set means
"full CI" (all lanes) - the safe default when nothing is known.

Lane names mirror tools/ci.sh steps and can be fed straight back in:

    tools/ci.sh --plan src/runtime/cloth.cpp            # {"lanes": [...], ...}
    BLACK_CI_LANES=build,systest,golden tools/ci.sh --skip-build

Usage:
    ci_plan.py [changed-file ...]
    ci_plan.py --files-from changed.txt
    ci_plan.py --git                 # git diff --name-only HEAD (+ untracked)
    ci_plan.py --self-test           # assert the mapping table, print PLAN_OK
"""

import json
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent

# Lane order = execution order in tools/ci.sh.
LANE_ORDER = ["build", "systest", "migtest", "flowtest", "advtest", "shoetest",
              "parlourtest", "aiping", "golden", "loccheck", "plan", "mcp", "package"]

ALL_LANES = list(LANE_ORDER)

# Each rule: (predicate description, matcher, lanes). First match wins per path.
def _under(prefix):
    return lambda p: p == prefix or p.startswith(prefix + "/")


RULES = [
    # Docs-only changes never need a build.
    ("docs only", _under("docs"), ["plan"]),
    ("top-level docs/meta", lambda p: p in ("README.md", "CMakeLists.txt") and p == "CMakeLists.txt",
     ["build", "systest", "golden"]),
    # The planner / CI script itself: full run.
    ("CI machinery", lambda p: p in ("tools/ci.sh", "tools/ci_plan.py"), ALL_LANES),
    ("MCP server", _under("tools/mcp_server.py"), ["mcp", "plan"]),
    ("packager", _under("tools/package_game.py"), ["package", "plan"]),
    ("build script/docker", lambda p: p == "tools/build.sh" or p.startswith("docker/"), ["plan"]),
    ("other tools", _under("tools"), ["plan", "loccheck"]),
    # Engine C++: broad by default; cloth/hair/skin additionally hammer shoetest.
    ("engine cloth/hair runtime", lambda p: p.startswith("src/runtime/") and
     any(k in p for k in ("cloth", "hair", "skin", "decal", "face")), ["build", "shoetest", "parlourtest", "systest", "golden"]),
    ("engine src", _under("src"), ["build", "systest", "migtest", "flowtest", "advtest",
                                   "shoetest", "parlourtest", "aiping", "golden", "loccheck"]),
    ("shaders", lambda p: p.startswith("shaders/") or p.endswith((".glsl", ".spv", ".frag", ".vert")),
     ["build", "golden", "parlourtest", "shoetest"]),
    # Project content: route by owning test.
    ("shoe test content", lambda p: "shoe" in p, ["shoetest"]),
    ("parlour test content", lambda p: "parlour" in p, ["parlourtest"]),
    ("harbour flow content", lambda p: "harbour" in p, ["flowtest"]),
    ("adventure content", lambda p: "adventure" in p or "advtest" in p, ["advtest"]),
    ("migtest content", lambda p: "mig" in p, ["migtest"]),
    ("systems content", lambda p: "systems" in p, ["systest"]),
    ("localization", _under("projects/glasshouse/content/loc"), ["loccheck"]),
    ("project content (generic)", _under("projects/glasshouse"), ["systest", "golden", "loccheck"]),
    ("third_party", _under("third_party"), ["build", "systest", "golden"]),
]

DEFAULT_LANES = ["build", "systest", "golden"]


def plan_for(changed):
    changed = [c.replace("\\", "/").lstrip("./") for c in changed if c.strip()]
    if not changed:
        return {"changed": [], "lanes": ALL_LANES,
                "reasons": {lane: ["(no changed files supplied - full CI)"] for lane in ALL_LANES}}
    reasons = {}
    for path in changed:
        lanes = None
        why = "default (unknown path)"
        for desc, match, rule_lanes in RULES:
            if match(path):
                lanes, why = rule_lanes, desc
                break
        if lanes is None:
            lanes = DEFAULT_LANES
        for lane in lanes:
            reasons.setdefault(lane, []).append(f"{path} ({why})")
    lanes = [l for l in LANE_ORDER if l in reasons]
    return {"changed": changed, "lanes": lanes, "reasons": reasons}


def git_changed():
    out = subprocess.run(["git", "diff", "--name-only", "HEAD"], cwd=REPO,
                         capture_output=True, text=True)
    files = [l for l in out.stdout.splitlines() if l.strip()]
    out2 = subprocess.run(["git", "ls-files", "--others", "--exclude-standard"], cwd=REPO,
                          capture_output=True, text=True)
    files += [l for l in out2.stdout.splitlines() if l.strip()]
    return files


SELF_TESTS = [
    (["docs/production_readiness.md"], ["plan"]),
    (["src/runtime/cloth.cpp"], ["build", "shoetest", "parlourtest", "systest", "golden"]),
    (["src/editor/editor.cpp"], ["build", "systest", "migtest", "flowtest", "advtest",
     "shoetest", "parlourtest", "aiping", "golden", "loccheck"]),  # generic engine C++: broad
    (["projects/glasshouse/content/scripts/shoe_fit_test.lua"], ["shoetest"]),
    (["projects/glasshouse/content/scripts/parlour_test.lua"], ["parlourtest"]),
    (["projects/glasshouse/content/loc/en.json"], ["loccheck"]),
    (["tools/mcp_server.py"], ["mcp", "plan"]),
    (["tools/package_game.py"], ["package", "plan"]),
    (["tools/ci.sh"], ALL_LANES),
    (["shaders/skin.glsl"], ["build", "golden", "parlourtest", "shoetest"]),
    (["totally/unknown.xyz"], ["build", "systest", "golden"]),
    ([], ALL_LANES),
]


def self_test():
    failures = []
    for changed, expect in SELF_TESTS:
        got = plan_for(changed)["lanes"]
        if got != [l for l in LANE_ORDER if l in expect]:
            failures.append(f"{changed}: got {got}, want order-filtered {expect}")
    if failures:
        for f in failures:
            print(f"PLAN_FAIL {f}")
        return 1
    print("PLAN_OK")
    return 0


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    if "--self-test" in argv:
        return self_test()
    changed = []
    if "--git" in argv:
        argv.remove("--git")
        try:
            changed += git_changed()
        except Exception as e:
            print(json.dumps({"error": f"--git failed: {e}"}))
            return 2
    if "--files-from" in argv:
        i = argv.index("--files-from")
        fname = argv[i + 1]
        argv = argv[:i] + argv[i + 2:]
        changed += [l.strip() for l in Path(fname).read_text(encoding="utf-8").splitlines() if l.strip()]
    changed += [a for a in argv if not a.startswith("-")]
    print(json.dumps(plan_for(changed), indent=1, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
