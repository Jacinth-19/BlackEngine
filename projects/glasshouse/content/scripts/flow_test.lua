-- flow_test.lua — end-to-end harbour gameplay flow test (run by tools/ci.sh):
--   interact -> dialogue -> quest advance, and fire -> crime -> witness -> wanted.
-- Needs the FlowTest entity in levels/harbour_flow.blevel (a harbour clone).
-- Run: blackplayer --level levels/harbour_flow.blevel --sim 150   (grep "[flowtest]")
-- Input is driven with input.press/release (synthetic action states), the
-- player character is teleported next to its targets each frame, and every
-- phase polls save/quest state with a generous timeout.
local T = {}
local pass, fail = 0, 0
local function check(name, cond)
  if cond then pass = pass + 1; print("[flowtest] PASS " .. name)
  else fail = fail + 1; print("[flowtest] FAIL " .. name) end
end

if not DLG then local f = loadscript("scripts/dialogue.lua"); if f then DLG = f() end end
if not BQ then local okf = loadscript("scripts/quest.lua"); if okf then local ok, m = pcall(okf); if ok then BQ = m end end end

local pl, mira, crates
local phase, tPhase, pressClock, pressCycle = 0, 0, 0, 0
local held = {}          -- action -> seconds remaining held down
local function pressFor(action, hold)
  input.press(action)
  held[action] = hold or .18
end
local function releaseAll()
  for a in pairs(held) do input.release(a) end
  held = {}
end
local function tpNear(e, dx, dz)
  if not e then return end
  local x, y, z = ent.pos(e)
  char.warp(pl, x + dx, y, z + dz)   -- warp (not set_pos): re-seats the character controller
end
local function posStr(e)
  if not e then return "nil" end
  local x, y, z = ent.pos(e)
  return string.format("%.2f, %.2f, %.2f", x, y, z)
end

function T:start()
  pl = ent.find("Player"); mira = ent.find("Mira"); crates = ent.find("CrateStack")
  check("entities present", pl ~= nil and mira ~= nil and crates ~= nil)
  check("dialogue+quest libs loaded", DLG ~= nil and BQ ~= nil)
  -- exercise texture-budget LRU eviction during the long harbour run
  gfx.texBudget(0.5)
  print("[flowtest] player at " .. posStr(pl) .. " mira at " .. posStr(mira) .. " crates at " .. posStr(crates))
  self.obj0 = BQ and BQ.objectiveText(pl)
  print("[flowtest] initial objective: " .. tostring(self.obj0))
  phase, tPhase = 0, 0
end

function T:update(dt)
  -- scheduled input releases
  for a, left in pairs(held) do
    left = left - dt
    if left <= 0 then input.release(a); held[a] = nil else held[a] = left end
  end
  tPhase = tPhase + dt

  if phase == 0 then
    -- approach Mira and press Interact until her dialogue starts
    tpNear(mira, 1.3, .4)
    pressClock = pressClock - dt
    if pressClock <= 0 then pressClock = 1.2; pressFor("interact") end
    if save.get("dlg_active", false) then
      check("dialogue started via interact", true)
      releaseAll()
      phase, tPhase, pressClock, pressCycle = 1, 0, 0, 0
    elseif tPhase > 15 then
      check("dialogue started via interact", false)
      releaseAll()
      phase, tPhase = 2, 0
    end
  elseif phase == 1 then
    -- advance the dialogue: Interact advances lines / cycles choices, Fire confirms
    pressClock = pressClock - dt
    if pressClock <= 0 then
      pressClock = .5
      pressCycle = pressCycle + 1
      pressFor(pressCycle % 3 == 0 and "fire" or "interact")
    end
    if not save.get("dlg_active", false) then
      check("dialogue completed", true)
      local ot = BQ and BQ.objectiveText(pl)
      print("[flowtest] objective after dialogue: " .. tostring(ot))
      check("quest advanced to brass-key step", ot ~= nil and string.find(string.lower(ot), "brass") ~= nil)
      releaseAll()
      phase, tPhase = 2, 0
    elseif tPhase > 45 then
      check("dialogue completed", false)
      releaseAll()
      phase, tPhase = 2, 0
    end
  elseif phase == 2 then
    -- commit the crate-smash crime: stand by the crates, press Fire
    tpNear(crates, 1.8, 0)
    pressClock = pressClock - dt
    if pressClock <= 0 then pressClock = 2.5; pressFor("fire", .3) end
    if save.get("crime", "") == "crate-smash" then
      check("crime committed via fire at crates", true)
      releaseAll()
      phase, tPhase = 3, 0
    elseif tPhase > 12 then
      check("crime committed via fire at crates", false)
      releaseAll()
      phase, tPhase = 3, 0
    end
  elseif phase == 3 then
    -- a courageous witness should see it, hurry to the guard post, wanted rises
    local w = save.get("wanted", 0) or 0
    if w >= 1 then
      check("witness reported; wanted raised", true)
      phase, tPhase = 4, 0
    elseif tPhase > 50 then
      check("witness reported; wanted raised", false)
      phase, tPhase = 4, 0
    end
  elseif phase == 4 then
    local used, budget, cached, pooled, evicted = gfx.texStats()
    print(string.format("[flowtest] texStats used=%.2f MB budget=%.2f cached=%d pooled=%d evicted=%d",
      used, budget, cached, pooled, evicted))
    check("texture eviction engaged under budget", (evicted or 0) > 0)
    check("texture memory bounded by budget (+slack)", used <= budget + 4)
    gfx.texBudget(0)
    print(string.format("[flowtest] DONE pass=%d fail=%d", pass, fail))
    game.quit()   -- let --sim/CI terminate promptly
    phase = 99
  end
end

return T
