# Packaging, per-target builds, and CI lanes

Four pieces borrowed from JasperEngine's shipping/tooling design
([`jasper_engine_check.md`](jasper_engine_check.md)), adapted to BlackEngine:

1. `tools/package_game.py` — prebuilt-player export (cook + manifest + player copy)
2. `tools/mcp_server.py` — MCP server over the editor/player CLI ([`mcp.md`](mcp.md))
3. Fail-loud, deterministic, staging-swap builds (in the packager and CI)
4. `tools/build.sh` per-target builds + `docker/` images + `tools/ci_plan.py` CI lanes

## Prebuilt-player packaging

```bash
python3 tools/package_game.py --project projects/glasshouse --target windows \
    --out dist/glasshouse-windows
python3 tools/package_game.py --target linux --out dist/glasshouse-linux
python3 tools/package_game.py --target macos --out dist/glasshouse-macos
python3 tools/package_game.py --verify dist/glasshouse-windows
```

The packager validates ("cooks") the project — player binary present *and*
right platform (MZ/ELF/Mach-O magic), every scene in `black.project.json`
present and parseable, `.spv` shaders present — then copies the player next
to the content, merging repo-root `content/` (cloth shaders, fonts) into
`content/` exactly as the Inno Setup script has always shipped it. Output
gets a `content-manifest.json`: sha256 + size for every file, sorted, no
timestamps, fixed mtimes — two runs over the same inputs are byte-identical
(verified: same manifest hash across runs; windows payload = 343 files,
matching the Inno installer's payload).

Guarantees:

- **Fail-loud**: all preflight problems are listed; exit non-zero. A package
  is never reported good with holes.
- **Staging swap**: built in `<out>.staging-<pid>`, hash-verified, then swapped
  into place. A failed run leaves the previous output untouched (CI's
  `package smoke` lane proves this with a bad-player run).
- **No self-shipping**: output inside the project dir is refused.
- `--verify` re-hashes a packaged dir (tamper detection included).
- macOS output is a minimal `.app` (Contents/MacOS + Resources + generated
  Info.plist). Code signing/notarization remains manual.

Inno hand-off: the windows package layout (`Glasshouse.exe` + `content/` +
`black.project.json` + `licenses/`) is what `Glasshouse.iss` ships; point
`/DBinExe=` at the packaged exe and the content sources are the same files
the packager just hashed.

## Per-target builds — `tools/build.sh`

```bash
tools/build.sh linux [--all]     # cmake -> build/linux (or $BLACK_BUILD_DIR); --all adds editor+cook
tools/build.sh windows           # zig cross-compile -> bin/blackplayer.exe
tools/build.sh web               # Emscripten probes (below)
tools/build.sh android [proj]    # blackdroid all -> APK
tools/build.sh docker-linux|docker-web|docker-android
```

- `linux`: sources `~/build/env.sh` (sandbox sysroot) when present; otherwise
  system packages (see `docker/linux.Dockerfile` for the list).
- `windows`: finds zig via `$BLACK_ZIG`, `~/build/dl/tc/zig-*/zig`, or PATH;
  reuses `~/build/winzig` when configured, else `build/winzig` with
  `tools/zig-toolchain.cmake`.
- `web`: **probes, not a port** — compiles the vendored Lua and
  `src/core/math.h` (`blk::` namespace) to wasm with emcc/em++ and runs them
  under node (`WASM_LUA_OK 42`, `MATH_OK dot=32…`). The full web export still
  needs the Dawn/WebGPU backend swap; see [`web_build_spike.md`](web_build_spike.md).
- `android`: delegates to `tools/blackdroid.py all` (first run fetches NDK
  pieces; physical-device run still pending).

Missing toolchains fail loud with the fix named.

## Docker images

`docker/linux.Dockerfile` (build + full CI on lavapipe), `docker/web.Dockerfile`
(emsdk probes), `docker/android.Dockerfile` (blackdroid). **Status: authored
but not yet build-verified** — the agent sandbox has no docker daemon. First
real `tools/build.sh docker-*` run is the verification step.

## CI lanes — `tools/ci_plan.py`

```bash
tools/ci.sh --plan src/runtime/cloth.cpp            # JSON plan, runs nothing
tools/ci.sh --plan --files-from changed.txt         # (ci_plan.py also takes --git)
BLACK_CI_LANES=build,systest,golden tools/ci.sh --skip-build
```

The planner maps changed paths to lanes (docs → plan-only; cloth/hair/skin
runtime → build+shoetest+parlourtest+…; test-owned content → its test;
unknown → safe default build+systest+golden; empty list → full CI), with
per-lane reasons. `BLACK_CI_LANES` filters `tools/ci.sh` to exactly those
lanes. Full CI is **13 steps**: build, systest, migtest, flowtest, advtest,
shoetest, parlourtest, aiping, golden, loccheck, plan, mcp, package — all
passing (Dec 2026).
