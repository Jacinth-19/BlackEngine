#!/bin/bash
# BlackEngine per-target build entry point.
#
#   tools/build.sh linux [--all]     desktop player (+editor/cook with --all)
#   tools/build.sh windows           cross-compile player with zig (winzig)
#   tools/build.sh web               Emscripten feasibility probes (Lua + core math)
#                                    -- full web port needs the Dawn/WebGPU backend,
#                                       see docs/web_build_spike.md
#   tools/build.sh android [proj]    blackdroid: setup+build+package -> APK
#   tools/build.sh docker-linux|docker-web|docker-android
#                                    build & run the docker/<target>.Dockerfile
#
# Env: BLACK_BUILD_DIR (linux build dir, default build/linux),
#      BLACK_ZIG (zig binary), BLACK_PROJECT (default projects/glasshouse).
# Fail-loud: a missing toolchain exits non-zero with the fix named.
set -u
cd "$(dirname "$0")/.." || exit 2
REPO=$PWD

fail() { echo "build: ERROR $*" >&2; exit 1; }
note() { echo "build: $*"; }

target=${1:-linux}
case "$target" in
  linux)
    BUILD_DIR=${BLACK_BUILD_DIR:-build/linux}
    # The sandbox sysroot (vendored deps) when present; a normal machine/build
    # image uses system packages instead (see docker/linux.Dockerfile).
    [ -f "$HOME/build/env.sh" ] && . "$HOME/build/env.sh"
    if [ ! -f "$BUILD_DIR/CMakeCache.txt" ]; then
      note "configuring $BUILD_DIR"
      cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release \
        || fail "cmake configure failed (deps? see docker/linux.Dockerfile for the package list)"
    fi
    TARGETS=blackplayer
    [ "${2:-}" = "--all" ] && TARGETS="blackplayer blackeditor blackcook"
    cmake --build "$BUILD_DIR" -j2 --target $TARGETS \
      || fail "linux build failed ($BUILD_DIR)"
    note "linux OK -> bin/blackplayer"
    ;;

  windows)
    ZIG=${BLACK_ZIG:-}
    if [ -z "$ZIG" ]; then
      ZIG=$(ls "$HOME"/build/dl/tc/zig-*/zig 2>/dev/null | head -1)
    fi
    [ -n "$ZIG" ] && [ -x "$ZIG" ] || fail "zig not found (set BLACK_ZIG=/path/to/zig); windows player cross-compile needs it"
    BUILD_DIR=${BLACK_WIN_BUILD_DIR:-$HOME/build/winzig}
    if [ ! -f "$BUILD_DIR/CMakeCache.txt" ]; then
      BUILD_DIR=build/winzig
      BLACK_ZIG=$ZIG cmake -S . -B "$BUILD_DIR" -DCMAKE_TOOLCHAIN_FILE=tools/zig-toolchain.cmake \
        -DCMAKE_BUILD_TYPE=Release || fail "winzig configure failed"
    fi
    BLACK_ZIG=$ZIG cmake --build "$BUILD_DIR" -j2 --target blackplayer \
      || fail "windows build failed ($BUILD_DIR)"
    note "windows OK -> bin/blackplayer.exe"
    ;;

  web)
    EMCC=${EMCC:-}
    [ -z "$EMCC" ] && command -v emcc >/dev/null && EMCC=$(command -v emcc)
    [ -z "$EMCC" ] && [ -x "$HOME/emsdk/upstream/emscripten/emcc" ] && EMCC=$HOME/emsdk/upstream/emscripten/emcc
    [ -n "$EMCC" ] || fail "emcc not found (install Emscripten SDK or set EMCC=...); see docs/web_build_spike.md"
    OUT=build/web-probe; mkdir -p "$OUT"
    note "web probe 1/2: Lua under wasm"
    cat > "$OUT/lua_probe.c" <<'EOF'
#include <stdio.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
int main(void) {
    lua_State *L = luaL_newstate();
    luaL_openlibs(L);
    if (luaL_dostring(L, "return 6*7")) { printf("LUA_ERR %s\n", lua_tostring(L, -1)); return 1; }
    printf("WASM_LUA_OK %d\n", (int)lua_tointeger(L, -1));
    lua_close(L);
    return 0;
}
EOF
    LUA_SRCS=""
    for f in third_party/lua/src/*.c; do
      case "$f" in */lua.c|*/luac.c) ;;
        *) LUA_SRCS="$LUA_SRCS $f";; esac
    done
    "$EMCC" -Ithird_party/lua/src -O1 -o "$OUT/lua_probe.js" "$OUT/lua_probe.c" $LUA_SRCS \
      || fail "lua wasm probe compile failed"
    command -v node >/dev/null || fail "node not found (needed to run wasm probes)"
    node "$OUT/lua_probe.js" | tee "$OUT/lua_probe.out" \
      || fail "lua wasm probe run failed"
    grep -q "WASM_LUA_OK 42" "$OUT/lua_probe.out" || fail "lua wasm probe wrong result (see $OUT/lua_probe.out)"
    note "web probe 2/2: core math header under wasm"
    EMXX=$(dirname "$EMCC")/em++
    [ -x "$EMXX" ] || EMXX=$(command -v em++ || true)
    [ -n "$EMXX" ] || fail "em++ not found next to emcc (needed for C++ core headers)"
    cat > "$OUT/math_probe.cpp" <<'EOF'
#include <stdio.h>
#include "src/core/math.h"
using namespace blk;
int main(void) {
    vec3 a(1.0f, 2.0f, 3.0f), b(4.0f, 5.0f, 6.0f);
    vec3 c = cross(a, b);
    printf("MATH_OK dot=%f cross=%f,%f,%f\n", dot(a, b), c.x, c.y, c.z);
    return 0;
}
EOF
    "$EMXX" -I. -O1 -o "$OUT/math_probe.js" "$OUT/math_probe.cpp" \
      || fail "core math wasm probe compile failed (see docs/web_build_spike.md)"
    node "$OUT/math_probe.js" | tee "$OUT/math_probe.out" \
      || fail "core math wasm probe run failed"
    grep -q "MATH_OK" "$OUT/math_probe.out" || fail "core math wasm probe wrong result"
    note "web probes OK (Lua + core math compile/run under wasm)."
    note "Full web export still needs the Dawn/WebGPU backend swap - docs/web_build_spike.md"
    ;;

  android)
    PROJ=${2:-${BLACK_PROJECT:-projects/glasshouse}}
    python3 tools/blackdroid.py all "$PROJ" \
      || fail "android build failed (see tools/blackdroid.py; first run fetches NDK pieces)"
    note "android OK (see $PROJ/dist_android)"
    ;;

  docker-linux|docker-web|docker-android)
    command -v docker >/dev/null || fail "docker not found; use the local target instead (tools/build.sh ${target#docker-})"
    T=${target#docker-}
    docker build -f "docker/$T.Dockerfile" -t "blackengine-$T" . \
      || fail "docker build ($T) failed"
    docker run --rm "blackengine-$T" \
      || fail "docker run ($T) failed"
    ;;

  -h|--help|help)
    sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'
    ;;
  *)
    fail "unknown target '$target' (linux|windows|web|android|docker-linux|docker-web|docker-android)"
    ;;
esac
