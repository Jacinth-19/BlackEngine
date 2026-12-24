-- adventure_game.lua — scene director for the Adventure Prototype
-- (levels/adventure.blevel, a Harbour Dusk variant):
--   find 2 brass keys (fountain + crate yard) -> sealed gate opens ->
--   open the sea chest with Interact. Dialogue/quest (Mira), the crate
--   crime and the wanted readout from Harbour Dusk still work alongside.
local Game = {}
if not DLG then local f = loadscript("scripts/dialogue.lua"); if f then DLG = f() end end
if not BI then local okf = loadscript("scripts/inventory.lua"); if okf then local ok, m = pcall(okf); if ok then BI = m end end end
if not BQ then local okf = loadscript("scripts/quest.lua"); if okf then local ok, m = pcall(okf); if ok then BQ = m end end end

local function dist2(ax, az, bx, bz) local dx, dz = ax - bx, az - bz; return dx * dx + dz * dz end

function Game:start()
  local ok = nav.bake()
  print("[adventure] nav bake: " .. tostring(ok) .. " ready=" .. tostring(nav.ready()))
  sound.play("ambience", .5, 1, true)
  save.set("crime", "")
  if BI then BI.loadDB("items.json") end
  if BQ then BQ.load("quests.json") end
  if BI and BQ then BQ.bindInventory(BI) end
  local pl0 = ent.find("Player")
  if BI and pl0 then BI.load(pl0) end
  if not save.get("wanted") then save.set("wanted", 0) end
  self.stage, self.keysFound, self.crimeCd = 0, 0, 0
  save.set("adv_stage", 0)
  print("[adventure] ready — find 2 brass keys (fountain + crate yard), then the sealed yard by the bell tower")
end

function Game:openGate()
  local gate = ent.find("SealedGate")
  if gate then
    local x, _, z = ent.pos(gate)
    ent.set_pos(gate, x, -4, z)   -- grind down into the quay
    fx.burst(x, 1.2, z, 0, 1, 0, 10, 5, 2, .7, 5, .03, .16, .12, 0)
  end
  sound.play("metal", .6, .8)
  self.stage = 1
  save.set("adv_stage", 1)
  print("[adventure] sealed gate opened")
end

function Game:openChest()
  local chest, lid, gold = ent.find("SeaChest"), ent.find("SeaChestLid"), ent.find("SeaChestGold")
  if lid then
    local x, y, z = ent.pos(lid)
    ent.set_pos(lid, x, y + .5, z - .62)
    ent.set_rot(lid, -55, 0, 0)
  end
  if gold then ent.show(gold, true) end
  if chest then
    local x, y, z = ent.pos(chest)
    fx.burst(x, y + 1, z, 0, 1, 0, 14, 6, 2, .8, 5, .03, .16, .12, 0)
  end
  sound.play("win", .7, 1)
  self.stage = 2
  save.set("adv_stage", 2)
  print("[adventure] sea chest opened — adventure complete")
end

function Game:update(dt)
  self.crimeCd = math.max(0, self.crimeCd - dt)
  local pl = ent.find("Player")
  if not pl then return end
  local px, py, pz = ent.pos(pl)

  -- brass-key pickups
  if self.stage == 0 then
    for _, nm in ipairs({ "AdventureKeyA", "AdventureKeyB" }) do
      local k = ent.find(nm)
      if k then
        local kx, ky, kz = ent.pos(k)
        if dist2(px, pz, kx, kz) < 1.69 and math.abs(py - ky) < 2.2 then
          ent.show(k, false)
          self.keysFound = self.keysFound + 1
          if BI then BI.give(pl, "brass_key", 1) end
          sound.play("pickup", .55, 1)
          fx.burst(kx, ky + .3, kz, 0, 1, 0, 8, 4, 2, .7, 5, .03, .16, .12, 0)
          print("[adventure] brass key " .. self.keysFound .. "/2")
          if self.keysFound >= 2 then self:openGate() end
        end
      end
    end
  end

  -- sea-chest interaction
  local prompt = nil
  if self.stage == 1 then
    local chest = ent.find("SeaChest")
    if chest then
      local cx, _, cz = ent.pos(chest)
      if dist2(px, pz, cx, cz) < 5.8 then
        prompt = "Interact — open the sea chest"
        if input.pressed("interact") and not save.get("dlg_active", false) then self:openChest() end
      end
    end
  elseif self.stage == 0 then
    local gate = ent.find("SealedGate")
    if gate then
      local gx, _, gz = ent.pos(gate)
      if dist2(px, pz, gx, gz) < 6.3 then prompt = "Sealed gate — it needs 2 brass keys" end
    end
  end

  -- objective + wanted readout (Harbour Dusk quest text takes over at the end)
  local top = nil
  if self.stage == 0 then
    top = string.format("Adventure — find 2 brass keys (%d/2)", self.keysFound)
  elseif self.stage == 1 then
    top = "Adventure — enter the sealed yard and open the sea chest"
  else
    if BQ then top = BQ.objectiveText(pl) end
    if not top then top = "Adventure complete — the sea chest is yours. Esc for the menu." end
  end
  if save.get("dlg_active", false) then top = "" prompt = nil end
  if top and top ~= "" then hud.text("tc", 0, 26, top, 19, 1, .9, .6, .95, 1) end
  if prompt then hud.text("tc", 0, 62, prompt, 17, 1, 1, 1, .95, 1) end
  local wanted = save.get("wanted", 0) or 0
  if wanted > 0 then
    local stars = ""
    for i = 1, wanted do stars = stars .. "*" end
    hud.text("tc", 0, 92, "WANTED " .. stars, 20, 1, .35, .3, 1, 1)
  end

  -- crime demo (shared with Harbour Dusk): fire near the crate stack
  if input.pressed("fire") and self.crimeCd <= 0 then
    local crates = ent.find("CrateStack")
    if crates then
      local cx, cy, cz = ent.pos(crates)
      if dist2(px, pz, cx, cz) < 9 then
        save.set("crime", "crate-smash")
        self.crimeCd = 6
        sound.play("glass0", .5, .7)
        fx.burst(cx, cy + 1, cz, 0, 1, 0, 8, 4, 2, .7, 5, .03, .16, .12, 0)
        print("[adventure] crime committed: crate-smash (witnesses: check your six)")
      end
    end
  end
end

return Game
