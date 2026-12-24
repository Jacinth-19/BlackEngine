#!/usr/bin/env python3
"""Import Audio2Face-3D blendshape data into a Black Engine face clip.

Audio2Face-3D (NVIDIA ACE) streams / exports 52 ARKit blendshape weights at
~30 Hz. This tool converts an export into the engine clip format consumed by
`anim.faceStream(entity, path)` (see docs/face_graph.md):

    {"fps": 30, "channels": [<52 ARKit names>], "frames": [[...], ...]}

Accepted inputs:
  - CSV with a header row of channel names (any subset of the 52; missing
    channels become 0). An optional leading `time`/`timestamp`/`frame`
    column is dropped; fps is then --fps or inferred from the timestamps.
  - JSON: {"fps": F, "frames": [{"jawOpen": 0.4, ...}, ...]}
  - JSON: {"fps": F, "channels": [...], "frames": [[...], ...]} (normalised)

Usage: python3 tools/a2f_import.py in.csv|in.json out.face.json [--fps 30]
"""
import csv
import json
import statistics
import sys

ARKIT52 = [
    "browDownLeft", "browDownRight", "browInnerUp", "cheekPuff", "cheekSquintLeft",
    "cheekSquintRight", "noseSneerLeft", "noseSneerRight", "jawForward", "jawLeft",
    "jawRight", "jawOpen", "mouthClose", "mouthDimpleLeft", "mouthDimpleRight",
    "mouthFrownLeft", "mouthFrownRight", "mouthGrinLeft", "mouthGrinRight", "mouthLeft",
    "mouthRight", "mouthLowerDownLeft", "mouthLowerDownRight", "mouthPressLeft",
    "mouthPressRight", "mouthPucker", "mouthRollLower", "mouthRollUpper",
    "mouthShrugLower", "mouthShrugUpper", "mouthSmileLeft", "mouthSmileRight",
    "mouthStretchLeft", "mouthStretchRight", "mouthUpperUpLeft", "mouthUpperUpRight",
    "mouthFunnel", "tongueOut", "eyeLookDownLeft", "eyeLookDownRight", "eyeLookInLeft",
    "eyeLookInRight", "eyeLookOutLeft", "eyeLookOutRight", "eyeLookUpLeft",
    "eyeLookUpRight", "eyeBlinkLeft", "eyeBlinkRight", "eyeSquintLeft", "eyeSquintRight",
    "eyeWideLeft", "eyeWideRight",
]
assert len(ARKIT52) == 52


def rows_from_csv(path, fps):
    with open(path, newline="") as f:
        r = list(csv.reader(f))
    if not r:
        raise SystemExit("empty csv")
    header = [h.strip() for h in r[0]]
    drop_time = header and header[0].lower() in ("time", "timestamp", "t", "frame", "index")
    times, frames = [], []
    for row in r[1:]:
        if not row or all(not c.strip() for c in row):
            continue
        vals = {}
        t = None
        for i, h in enumerate(header):
            if i >= len(row):
                break
            if drop_time and i == 0:
                try:
                    t = float(row[i])
                except ValueError:
                    pass
                continue
            try:
                vals[h] = float(row[i])
            except ValueError:
                vals[h] = 0.0
        if t is not None:
            times.append(t)
        frames.append(vals)
    if fps is None and len(times) > 1:
        dts = [b - a for a, b in zip(times, times[1:]) if b > a]
        if dts:
            med = statistics.median(dts)
            if med > 0:
                fps = round(1.0 / med, 3)
    return frames, fps or 30.0


def rows_from_json(path, fps):
    data = json.load(open(path))
    frames = data["frames"]
    fps = data.get("fps", fps or 30.0)
    if frames and isinstance(frames[0], list):
        chans = data.get("channels", [])
        return [dict(zip(chans, fr)) for fr in frames], fps
    return frames, fps


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    src, dst = sys.argv[1], sys.argv[3] if len(sys.argv) > 3 else None
    fps = None
    args = sys.argv[1:]
    out = None
    i = 0
    pos = []
    while i < len(args):
        if args[i] == "--fps" and i + 1 < len(args):
            fps = float(args[i + 1])
            i += 2
        else:
            pos.append(args[i])
            i += 1
    if len(pos) != 2:
        raise SystemExit("usage: a2f_import.py <in> <out> [--fps N]")
    src, out = pos
    dicts, fps = (rows_from_json(src, fps) if src.endswith(".json")
                  else rows_from_csv(src, fps))
    if not dicts:
        raise SystemExit("no frames found in input")
    known = set(ARKIT52)
    unknown = sorted({k for d in dicts for k in d} - known)
    if unknown:
        print(f"warning: dropping unknown channels: {', '.join(unknown)}", file=sys.stderr)
    frames = [[round(max(0.0, min(1.0, float(d.get(c, 0.0) or 0.0))), 4) for c in ARKIT52]
              for d in dicts]
    clip = {"fps": fps, "channels": ARKIT52, "frames": frames,
            "source": src, "imported_by": "tools/a2f_import.py"}
    with open(out, "w") as f:
        json.dump(clip, f, indent=1)
    print(f"wrote {out}: {len(frames)} frames @ {fps} fps, {len(ARKIT52)} channels")


if __name__ == "__main__":
    main()
