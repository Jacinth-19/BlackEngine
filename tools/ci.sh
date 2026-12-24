#!/bin/bash
# Black Engine CI — build + Lua systest + harbour flow test + save-migration
# test + golden screenshot + localization check. Designed to run on a headless
# Linux box with software Vulkan (llvmpipe) under Xvfb; on a real GPU the same
# steps apply (goldens are machine-specific — regenerate with UPDATE_GOLDENS=1).
#
# Usage: tools/ci.sh [--skip-build]
#        tools/ci.sh --plan [changed-file...]  print lane plan (tools/ci_plan.py), run nothing
#        BLACK_CI_LANES=a,b,c  run only those lanes (build,systest,migtest,flowtest,advtest,
#                             shoetest,parlourtest,aiping,golden,loccheck,plan,mcp,package)
# Env:   BLACK_PROJECT   project dir (default projects/glasshouse)
#        BLACK_BUILD_DIR build dir (default $HOME/build/desktop, else build/desktop)
#        BLACK_PLAYER    player binary (default bin/blackplayer)
#        UPDATE_GOLDENS=1  (re)record golden screenshots instead of comparing
#        (golden capture uses --step + --frames + --shot for bit-deterministic frames)
# Exit code is non-zero if any step fails. Logs land in <project>/tests/logs/.
set -u
cd "$(dirname "$0")/.." || exit 2
PROJ=${BLACK_PROJECT:-projects/glasshouse}
BIN=${BLACK_PLAYER:-bin/blackplayer}
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN";; esac
BUILD_DIR=${BLACK_BUILD_DIR:-$HOME/build/desktop}
[ -d "$BUILD_DIR" ] || BUILD_DIR=build/desktop
LOGS="$PROJ/tests/logs"; mkdir -p "$LOGS" "$PROJ/tests/goldens"
PASS=0; FAIL=0
ok()   { echo "[ci] PASS $1"; PASS=$((PASS+1)); }
bad()  { echo "[ci] FAIL $1"; FAIL=$((FAIL+1)); }
LANES=${BLACK_CI_LANES:-}
want() { [ -z "$LANES" ] || case ",$LANES," in *",$1,"*) return 0 ;; *) return 1 ;; esac; }
if [ "${1:-}" = "--plan" ]; then shift; exec python3 tools/ci_plan.py "$@"; fi

SYS=$HOME/build/dl/sys/usr
if [ -d "$SYS/lib" ]; then
  export LD_LIBRARY_PATH=$SYS/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
  export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
  export VK_LAYER_PATH=$SYS/share/vulkan/explicit_layer.d
fi
export DISPLAY=${DISPLAY:-:7} BLACK_AUDIO_NULL=1
if ! (command -v xdpyinfo >/dev/null && xdpyinfo -display "$DISPLAY" >/dev/null 2>&1); then
  pgrep -x Xvfb >/dev/null || (Xvfb :7 -screen 0 1600x900x24 >/dev/null 2>&1 &)
  export DISPLAY=:7
  sleep 1
fi

run_grep() { # name logfile timeout_secs grep_pattern -- cmd...
  local name=$1 log=$2 tmo=$3 pat=$4; shift 4; [ "$1" = "--" ] && shift
  echo "[ci] --- $name: $*"
  ( cd "$PROJ" && timeout "$tmo" "$@" ) > "$LOGS/$log" 2>&1
  if grep -Eq "$pat" "$LOGS/$log"; then ok "$name"; else bad "$name (see $LOGS/$log)"; fi
}

if [ "${1:-}" != "--skip-build" ] && want build; then
  echo "[ci] --- build ($BUILD_DIR)"
  [ -f "$HOME/build/env.sh" ] && . "$HOME/build/env.sh"
  if cmake --build "$BUILD_DIR" -j2 --target blackplayer blackeditor > "$LOGS/build.log" 2>&1; then
    ok "build"
  else bad "build (see $LOGS/build.log)"; fi
else
  echo "[ci] --- build skipped"
fi

# 1) Lua systems test (48 checks incl. profile APIs, save versioning, tex stats)
want systest && run_grep systest systest.log 60 '\[systest\] DONE pass=[0-9]+ fail=0' -- "$BIN" --level levels/systems.blevel --size 640x360
pkill -x blackplayer 2>/dev/null

# 2) Save-format migration E2E (legacy v1 slot -> onSaveMigrate)
want migtest && run_grep migtest migtest.log 120 '\[migtest\] DONE pass=[0-9]+ fail=0' -- "$BIN" --level levels/migtest.blevel --sim 10 --size 640x360
pkill -x blackplayer 2>/dev/null

# 3) Harbour gameplay flow: interact->dialogue->quest, fire->crime->witness->wanted
want flowtest && run_grep flowtest flowtest.log 300 '\[flowtest\] DONE pass=[0-9]+ fail=0' -- "$BIN" --level levels/harbour_flow.blevel --sim 130 --size 640x360
pkill -x blackplayer 2>/dev/null

# 3b) Adventure prototype flow: brass keys -> sealed gate -> sea chest (CC0 scene)
want advtest && run_grep advtest advtest.log 240 '\[advtest\] DONE pass=[0-9]+ fail=0' -- "$BIN" --level levels/adventure_test.blevel --sim 60 --size 640x360
pkill -x blackplayer 2>/dev/null

# 3d) Sakura Rabbit demos: automatic shoe fitting + dissolve + interactive knit grab/tear
want shoetest && run_grep shoetest shoetest.log 300 '\[shoetest\] DONE pass=[0-9]+ fail=0' -- "$BIN" --level levels/shoe_test.blevel --frames 400 --step 0.033333 --size 640x360 --eye "2.4,1.9,5.2,0.7,1.0,-0.4"
pkill -x blackplayer 2>/dev/null

# 3e) Parlour demo: planar mirror + wine glass/tequila/caustics/condensation drips + spot/area lights + tattoo decals + weather
want parlourtest && run_grep parlourtest parlourtest.log 300 '\[parlourtest\] DONE pass=[0-9]+ fail=0' -- "$BIN" --level levels/parlour.blevel --frames 400 --step 0.033333 --size 640x360 --eye "1.9,1.5,1.9,-0.45,0.95,-1.15"
pkill -x blackplayer 2>/dev/null

# 3c) Engine AI assistant: provider round-trip against a mock local model server
if want aiping; then
echo "[ci] --- ai ping (mock local model)"
python3 tools/mock_ai.py 11499 > "$LOGS/mockai.log" 2>&1 &
MOCKPID=$!
sleep 1
M1=$(BLACK_AI_BASE_URL=http://127.0.0.1:11499 BLACK_AI_MODEL=mock timeout 30 "$BIN" --aiping "hello copilot" 2>/dev/null)
M2=$(BLACK_AI_TYPE=openai BLACK_AI_BASE_URL=http://127.0.0.1:11499/v1 timeout 30 "$BIN" --aiping "add a crate please" 2>/dev/null)
kill $MOCKPID 2>/dev/null
if [ "$M1" = "MOCK_OK" ] && printf '%s' "$M2" | grep -q create_entity; then ok "ai ping (ollama + openai-compat mock)"; else bad "ai ping (see $LOGS/mockai.log)"; fi
fi

# 4) Golden screenshot (static scene, fixed camera; bit-stable on one machine)
if want golden; then
GOLD="$PROJ/tests/goldens/golden.png" SHOT="$LOGS/golden_new.png"
echo "[ci] --- golden capture (fixed-step engine screenshot)"
rm -f "$SHOT"
SHOT_ABS="$PWD/$SHOT"
( cd "$PROJ" && timeout 240 "$BIN" --level levels/golden.blevel --eye 0,2.2,12,0,1.8,0 --size 1280x720 --step 0.0166667 --frames 121 --shot "$SHOT_ABS" ) > "$LOGS/golden.log" 2>&1
pkill -x blackplayer 2>/dev/null; sleep 1
if [ "${UPDATE_GOLDENS:-0}" = "1" ] || [ ! -f "$GOLD" ]; then
  if [ -s "$SHOT" ]; then cp "$SHOT" "$GOLD" && ok "golden recorded"; else bad "golden capture (empty shot)"; fi
elif [ -s "$SHOT" ]; then
  AE=$(compare -metric AE -fuzz 3% "$GOLD" "$SHOT" null: 2>&1 | grep -Eo '[0-9]+' | tail -1)
  TOTAL=$(identify -format '%[fx:w*h]' "$SHOT" 2>/dev/null)
  echo "[ci] golden diff pixels: ${AE:-?} / ${TOTAL:-?}"
  if [ -n "${AE:-}" ] && [ -n "${TOTAL:-}" ] && [ "$TOTAL" -gt 0 ] && [ $((AE * 200)) -le "$TOTAL" ]; then
    ok "golden screenshot (<=0.5% pixels differ)"
  else bad "golden screenshot differs (see $LOGS/golden_new.png)"; fi
else
  bad "golden capture (empty shot)"
fi
fi

# 5) Localization coverage (missing en keys are fatal; fr coverage is advisory)
if want loccheck; then
  if python3 tools/loccheck.py "$PROJ" > "$LOGS/loccheck.log" 2>&1; then ok "loccheck"; else bad "loccheck (see $LOGS/loccheck.log)"; fi
fi

# 6) CI lane planner: self-test of the changed-file -> lanes mapping
if want plan; then
  if python3 tools/ci_plan.py --self-test > "$LOGS/plan.log" 2>&1; then ok "ci plan self-test"; else bad "ci plan self-test (see $LOGS/plan.log)"; fi
fi

# 7) MCP server: protocol self-test (initialize/tools/list/tools/call over stdio)
if want mcp; then
  if python3 tools/mcp_server.py --self-test > "$LOGS/mcp.log" 2>&1; then ok "mcp self-test"; else bad "mcp self-test (see $LOGS/mcp.log)"; fi
fi

# 8) Prebuilt-player packaging smoke: windows package + verify + fail-loud
#    (a bad-player run must fail AND leave the previous good output intact)
if want package; then
  PKGS="$PWD/build/pkg-smoke"
  if python3 tools/package_game.py --project "$PROJ" --target windows --out "$PKGS" > "$LOGS/package.log" 2>&1 \
     && python3 tools/package_game.py --verify "$PKGS" >> "$LOGS/package.log" 2>&1 \
     && ! python3 tools/package_game.py --project "$PROJ" --target windows --player /nonexistent/blackplayer.exe --out "$PKGS" >> "$LOGS/package.log" 2>&1 \
     && python3 tools/package_game.py --verify "$PKGS" >> "$LOGS/package.log" 2>&1; then
    ok "package smoke (prebuilt windows + verify + fail-loud)"
  else bad "package smoke (see $LOGS/package.log)"; fi
fi

echo "[ci] SUMMARY pass=$PASS fail=$FAIL"
[ "$FAIL" -eq 0 ]
