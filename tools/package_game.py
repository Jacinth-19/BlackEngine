#!/usr/bin/env python3
"""
package_game - BlackEngine prebuilt-player packaging.

Model (borrowed from JasperEngine's shipping design, adapted to BlackEngine):
cook/validate the project, write a content manifest (sha256 for every file),
and place the result next to a *prebuilt* player binary. No compiler is needed
at packaging time, so this runs anywhere the player binaries already exist.

Guarantees:
  * Fail-loud: every preflight problem (missing player, missing scene,
    unparseable .blevel, wrong-platform player binary, ...) is reported and
    the command exits non-zero. A package is never reported good with holes.
  * Staging swap: output is built in "<out>.staging-<pid>" and only swapped
    into place once complete *and verified*. A failed/cancelled run leaves
    the previous output untouched.
  * Deterministic: sorted manifest, no timestamps, fixed file mtimes - two
    runs over the same inputs produce identical manifests (and trees).
  * The output folder may not live inside the project (the packager would
    ship its own output back into itself).

Usage:
  tools/package_game.py --project projects/glasshouse --target windows \
      --out dist/glasshouse-windows [--player PATH]
  tools/package_game.py --verify dist/glasshouse-windows

Targets: windows (bin/blackplayer.exe), linux (bin/blackplayer), macos
(bin/macos/blackplayer inside a minimal .app bundle when present).
Repo-root content/ (cloth shaders, fonts) is merged into content/ exactly as
the Inno Setup script has always shipped it; a collision with *different*
bytes is an error, identical bytes dedupe.
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
FIXED_MTIME = 315532800  # 1980-01-01T00:00:00Z - determinism, not nostalgia
EXCLUDE_NAMES = {".DS_Store", "__pycache__"}
EXCLUDE_SUFFIXES = (".autosave",)


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def magic_kind(path: Path):
    try:
        with open(path, "rb") as f:
            head = f.read(4)
    except OSError:
        return None
    if head[:2] == b"MZ":
        return "windows"
    if head[:4] == b"\x7fELF":
        return "linux"
    if head[:4] in (b"\xfe\xed\xfa\xcf", b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe"):
        return "macos"
    return None


def default_player(target: str) -> Path:
    if target == "windows":
        return REPO / "bin" / "blackplayer.exe"
    if target == "macos":
        return REPO / "bin" / "macos" / "blackplayer"
    return REPO / "bin" / "blackplayer"


def slug(name: str) -> str:
    s = re.sub(r"[^A-Za-z0-9_-]+", "", name.strip())
    return s or "BlackEngineGame"


def iter_files(root: Path):
    for dp, dns, fns in os.walk(root):
        dns[:] = sorted(d for d in dns if d not in EXCLUDE_NAMES)
        for fn in sorted(fns):
            if fn in EXCLUDE_NAMES or fn.endswith(EXCLUDE_SUFFIXES) or ".autosave." in fn:
                continue
            yield Path(dp) / fn


def preflight(project: Path, target: str, player: Path):
    """Collect *all* problems; returns (errors, project_json)."""
    errors = []
    pj_path = project / "black.project.json"
    pj = None
    if not pj_path.is_file():
        errors.append(f"project file missing: {pj_path}")
    else:
        try:
            pj = json.loads(pj_path.read_text(encoding="utf-8"))
        except Exception as e:
            errors.append(f"project file unparseable: {pj_path} ({e})")

    if not player.is_file():
        errors.append(f"player binary missing for target {target!r}: {player} "
                      f"(build it first, or pass --player)")
    else:
        kind = magic_kind(player)
        if kind != target:
            errors.append(f"player binary is {kind or 'unknown-format'}, target is {target!r}: {player}")

    if pj is not None:
        content = project / "content"
        if not content.is_dir():
            errors.append(f"content dir missing: {content}")
        scenes = list(pj.get("scenes") or [])
        if pj.get("startLevel") and pj["startLevel"] not in scenes:
            scenes.append(pj["startLevel"])
        for scene in scenes:
            sp = content / scene
            if not sp.is_file():
                errors.append(f"scene listed in black.project.json missing: content/{scene}")
                continue
            try:
                json.loads(sp.read_text(encoding="utf-8"))
            except Exception as e:
                errors.append(f"scene unparseable: content/{scene} ({e})")
        if not list((REPO / "content").rglob("*.spv")) and not list(content.rglob("*.spv")):
            errors.append("no .spv shaders found under content/ (cloth shaders ship from repo content/cloth)")
    return errors, pj


def build(project: Path, target: str, player: Path, out: Path):
    errors, pj = preflight(project, target, player)
    if errors:
        for e in errors:
            print(f"package: ERROR {e}")
        return 1

    project = project.resolve()
    out = out.resolve()
    if out == project or project in out.parents:
        print(f"package: ERROR output folder may not be inside the project: {out}")
        return 1
    if out == REPO or REPO in out.parents and out.parent == REPO.parent:
        print(f"package: ERROR refusing to replace the repo root: {out}")
        return 1

    name = slug(pj.get("name", "BlackEngineGame"))
    version = str(pj.get("version", "0"))
    exe_name = name + (".exe" if target == "windows" else "")
    staging = out.with_name(f"{out.name}.staging-{os.getpid()}")
    if staging.exists():
        shutil.rmtree(staging)

    def dest_root(rel_pkg: str) -> Path:
        return staging / rel_pkg

    try:
        staging.mkdir(parents=True)

        # --- player -----------------------------------------------------
        if target == "macos":
            macos_dir = dest_root(f"{name}.app/Contents/MacOS")
            macos_dir.mkdir(parents=True)
            player_dest = macos_dir / exe_name
            res_dir = dest_root(f"{name}.app/Contents/Resources")
            res_dir.mkdir(parents=True)
            bundle_id = pj.get("bundleId") or pj.get("android", {}).get("package") or "org.blackengine.game"
            plist = f"""<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>{name}</string>
  <key>CFBundleDisplayName</key><string>{name}</string>
  <key>CFBundleIdentifier</key><string>{bundle_id}</string>
  <key>CFBundleExecutable</key><string>{exe_name}</string>
  <key>CFBundleVersion</key><string>{version}</string>
  <key>CFBundleShortVersionString</key><string>{version}</string>
  <key>CFBundlePackageType</key><string>APPL</string>
</dict>
</plist>
"""
            (dest_root(f"{name}.app/Contents") / "Info.plist").write_text(plist, encoding="utf-8")
            content_base = res_dir / "content"
        else:
            player_dest = staging / exe_name
            content_base = staging / "content"
        shutil.copy2(player, player_dest)
        if target != "windows":
            player_dest.chmod(0o755)

        # --- content (project first, then repo-root merge) --------------
        written = {}  # rel path (posix, package-relative) -> source

        def copy_tree(src_root: Path, dst_root: Path, pkg_prefix: str):
            for src in iter_files(src_root):
                rel = src.relative_to(src_root)
                key = f"{pkg_prefix}/{rel.as_posix()}"
                dst = dst_root / rel
                if key in written:
                    if sha256(src) != sha256(written[key]):
                        raise RuntimeError(f"content collision with different bytes: {key} "
                                           f"({written[key]} vs {src})")
                    continue  # identical bytes: dedupe
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, dst)
                written[key] = src

        copy_tree(project / "content", content_base,
                  f"{name}.app/Contents/Resources/content" if target == "macos" else "content")
        repo_content = REPO / "content"
        if repo_content.is_dir():
            copy_tree(repo_content, content_base,
                      f"{name}.app/Contents/Resources/content" if target == "macos" else "content")

        # --- project file + licenses ------------------------------------
        if target == "macos":
            shutil.copy2(project / "black.project.json",
                         dest_root(f"{name}.app/Contents/Resources") / "black.project.json")
        else:
            shutil.copy2(project / "black.project.json", staging / "black.project.json")
        lic = project / "licenses"
        if lic.is_dir() and any(lic.iterdir()):
            copy_tree(lic, (dest_root(f"{name}.app/Contents/Resources") / "licenses")
                      if target == "macos" else (staging / "licenses"),
                      f"{name}.app/Contents/Resources/licenses" if target == "macos" else "licenses")

        # --- deterministic mtimes ---------------------------------------
        for dp, dns, fns in os.walk(staging):
            for fn in fns:
                os.utime(Path(dp) / fn, (FIXED_MTIME, FIXED_MTIME))
            os.utime(dp, (FIXED_MTIME, FIXED_MTIME))

        # --- manifest ----------------------------------------------------
        files = []
        for dp, dns, fns in os.walk(staging):
            dns.sort()
            for fn in sorted(fns):
                p = Path(dp) / fn
                rel = p.relative_to(staging).as_posix()
                files.append({"path": rel, "sha256": sha256(p), "size": p.stat().st_size})
        files.sort(key=lambda e: e["path"])
        manifest = {
            "format": 1,
            "project": pj.get("name", name),
            "version": version,
            "target": target,
            "player": player_dest.relative_to(staging).as_posix(),
            "playerSha256": sha256(player_dest),
            "fileCount": len(files),
            "totalBytes": sum(e["size"] for e in files),
            "files": files,
        }
        (staging / "content-manifest.json").write_text(
            json.dumps(manifest, indent=1, sort_keys=True) + "\n", encoding="utf-8")
        os.utime(staging / "content-manifest.json", (FIXED_MTIME, FIXED_MTIME))

        # --- verify staged tree before swap ------------------------------
        rc = verify_dir(staging, quiet=True)
        if rc != 0:
            print("package: ERROR staged tree failed verification; output left untouched")
            return 1

        # --- swap into place --------------------------------------------
        old = None
        if out.exists():
            old = out.with_name(f"{out.name}.old-{os.getpid()}")
            if old.exists():
                shutil.rmtree(old)
            os.rename(out, old)
        try:
            os.rename(staging, out)
        except Exception:
            if old is not None and old.exists() and not out.exists():
                os.rename(old, out)
            raise
        if old is not None:
            shutil.rmtree(old)
        print(f"package: OK {pj.get('name', name)} {version} ({target}) -> {out} "
              f"[{manifest['fileCount']} files, {manifest['totalBytes']} bytes, "
              f"manifest sha256 {sha256(out / 'content-manifest.json')[:16]}...]")
        return 0
    except Exception as e:
        print(f"package: ERROR {e}")
        return 1
    finally:
        if staging.exists():
            shutil.rmtree(staging, ignore_errors=True)


def verify_dir(pkg: Path, quiet=False):
    manifest_path = pkg / "content-manifest.json"
    if not manifest_path.is_file():
        print(f"package: ERROR no content-manifest.json in {pkg}")
        return 1
    try:
        m = json.loads(manifest_path.read_text(encoding="utf-8"))
    except Exception as e:
        print(f"package: ERROR manifest unparseable: {e}")
        return 1
    errors = []
    seen = set()
    for e in m.get("files", []):
        p = pkg / e["path"]
        seen.add(e["path"])
        if not p.is_file():
            errors.append(f"missing file: {e['path']}")
        elif p.stat().st_size != e["size"] or sha256(p) != e["sha256"]:
            errors.append(f"hash mismatch: {e['path']}")
    for p in iter_files(pkg):
        rel = p.relative_to(pkg).as_posix()
        if rel != "content-manifest.json" and rel not in seen:
            errors.append(f"extra file not in manifest: {rel}")
    if m.get("playerSha256"):
        pp = pkg / m.get("player", "")
        if not pp.is_file() or sha256(pp) != m["playerSha256"]:
            errors.append(f"player mismatch: {m.get('player')}")
    if errors:
        for e in errors[:50]:
            print(f"package: ERROR verify: {e}")
        if len(errors) > 50:
            print(f"package: ERROR verify: ... and {len(errors) - 50} more")
        return 1
    if not quiet:
        print(f"package: verify OK {pkg} ({m.get('fileCount')} files, target {m.get('target')})")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--project", default="projects/glasshouse", help="project dir (default projects/glasshouse)")
    ap.add_argument("--target", choices=["windows", "linux", "macos"], default="linux")
    ap.add_argument("--player", default=None, help="player binary (default: bin/ for the target)")
    ap.add_argument("--out", default=None, help="output dir (default dist/<project>-<target>)")
    ap.add_argument("--verify", metavar="DIR", default=None, help="verify an existing package dir and exit")
    args = ap.parse_args(argv)

    if args.verify:
        return verify_dir(Path(args.verify))
    project = Path(args.project)
    if not project.is_absolute():
        project = REPO / project if (REPO / project).is_dir() else Path.cwd() / project
    player = Path(args.player) if args.player else default_player(args.target)
    if not player.is_absolute():
        player = REPO / player if (REPO / player).exists() else Path.cwd() / player
    out = Path(args.out) if args.out else REPO / "dist" / f"{project.name}-{args.target}"
    if not out.is_absolute():
        out = Path.cwd() / out
    t0 = time.time()
    rc = build(project, args.target, player, out)
    if rc == 0:
        print(f"package: done in {time.time() - t0:.1f}s")
    return rc


if __name__ == "__main__":
    sys.exit(main())
