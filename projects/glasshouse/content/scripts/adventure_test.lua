-- adventure_test.lua — adventure prototype flow test (run by tools/ci.sh):
--   warp to each brass key (pickup), gate opens, warp to the sea chest,
--   Interact opens it. Needs the AdvTest entity in levels/adventure_test.blevel.
-- Run: blackplayer --level levels/adventure_test.blevel --sim 60   (grep "[advtest]")
local T = {}
local pass, fail = 0, 0
local function check(name, cond)
  if cond then pass = pass + 1; print("[advtest] PASS " .. name)
  else fail = fail + 1; print("[advtest] FAIL " .. name) end
end

local pl, keyA, keyB, gate, chest
local phase, tPhase, pressClock = 0, 0, 0
local held = {}
local function pressFor(action, hold) input.press(action); held[action] = hold or .18 end
local function releaseAll() for a in pairs(held) do input.release(a) end held = {} end
local function tpNear(e, dx, dz)
  if not e then return end
  local x, y, z = ent.pos(e)
  char.warp(pl, x + dx, y + .2, z + dz)
end

function T:start()
  pl = ent.find("Player"); keyA = ent.find("AdventureKeyA"); keyB = ent.find("AdventureKeyB")
  gate = ent.find("SealedGate"); chest = ent.find("SeaChest")
  check("entities present", pl ~= nil and keyA ~= nil and keyB ~= nil and gate ~= nil and chest ~= nil)
  phase, tPhase = 0, 0
end

function T:update(dt)
  for a, left in pairs(held) do
    left = left - dt
    if left <= 0 then input.release(a); held[a] = nil else held[a] = left end
  end
  tPhase = tPhase + dt

  if phase == 0 then
    tpNear(keyA, .7, .3)
    if not ent.shown(keyA) then
      check("first brass key picked up", true)
      phase, tPhase = 1, 0
    elseif tPhase > 10 then
      check("first brass key picked up", false)
      phase, tPhase = 1, 0
    end
  elseif phase == 1 then
    tpNear(keyB, .7, .3)
    if (save.get("adv_stage", 0) or 0) >= 1 then
      check("second key opened the sealed gate", true)
      releaseAll()
      phase, tPhase = 2, 0
    elseif tPhase > 10 then
      check("second key opened the sealed gate", false)
      phase, tPhase = 2, 0
    end
  elseif phase == 2 then
    tpNear(chest, 1.2, .8)
    pressClock = pressClock - dt
    if pressClock <= 0 then pressClock = 1.2; pressFor("interact") end
    if (save.get("adv_stage", 0) or 0) >= 2 then
      check("sea chest opened via interact", true)
      releaseAll()
      phase, tPhase = 3, 0
    elseif tPhase > 12 then
      check("sea chest opened via interact", false)
      releaseAll()
      phase, tPhase = 3, 0
    end
  elseif phase == 3 then
    local gx, gy, gz = ent.pos(gate)
    check("gate lowered below the quay", gy < -1)
    print(string.format("[advtest] DONE pass=%d fail=%d", pass, fail))
    game.quit()
    phase = 99
  end
end

return T
