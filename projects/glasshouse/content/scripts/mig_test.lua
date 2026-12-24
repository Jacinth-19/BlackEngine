-- mig_test.lua — save format versioning / migration end-to-end test (tools/ci.sh).
-- Boot 1: write a real slot via save.write, strip the "v" field from the file
-- (simulating a legacy v1 slot), then save.read it back. The deferred load
-- restarts play in a fresh Lua VM; boot 2 defines onSaveMigrate, and the first
-- save.get applies it, finishing with [migtest] DONE.
-- Run: blackplayer --level levels/migtest.blevel --sim 10   (grep "[migtest]")
local T = {}
local pass, fail = 0, 0
local function check(name, cond)
  if cond then pass = pass + 1; print("[migtest] PASS " .. name)
  else fail = fail + 1; print("[migtest] FAIL " .. name) end
end

function T:start()
  if save.loadedVersion() == 1 then
    -- boot 2: the legacy slot was loaded; migrate its state {"hero","coins"}
    local function onSaveMigrate(st, fromV)
      st.migrated_from = fromV
      st.coins_doubled = (st.coins or 0) * 2
      return st
    end
    _G.onSaveMigrate = onSaveMigrate
    check("loadedVersion reports legacy slot", save.loadedVersion() == 1)
    check("format version is current", save.version() == 2)
    check("migrator ran on first state access", save.get("migrated_from") == 1)
    check("legacy state preserved", save.get("hero") == "ada" and save.get("coins") == 5)
    check("migrator transform applied", save.get("coins_doubled") == 10)
    print(string.format("[migtest] DONE pass=%d fail=%d", pass, fail))
    game.quit()
    return
  end
  -- boot 1: create a slot, degrade it to legacy v1 by removing "v", reload it
  save.set("hero", "ada")
  save.set("coins", 5)
  check("slot write", save.write(89, "MigTest legacy"))
  local path = "saved/saves/slot89.json"
  local tmp = io.open(path .. ".tmp", "r")
  check("slot write left no temp file", tmp == nil)
  if tmp then tmp:close() end
  local f = io.open(path, "r")
  check("slot file readable", f ~= nil)
  if not f then print("[migtest] DONE pass=" .. pass .. " fail=" .. (fail + 1)); return end
  local txt = f:read("a"); f:close()
  check("slot stamped v2", string.find(txt, '"v"%s*:%s*2') ~= nil)
  txt = string.gsub(txt, '"v"%s*:%s*2%s*,?', "")
  check("legacy strip removed v", string.find(txt, '"v"%s*:') == nil)
  local w = io.open(path, "w"); w:write(txt); w:close()
  check("slot read requested", save.read(89))
  print("[migtest] legacy slot queued; play restarts and migration runs in boot 2")
end

return T
