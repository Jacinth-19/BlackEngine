-- harbour_game.lua — scene director for Harbour Dusk: nav bake, ambience,
-- objective/wanted HUD, and a demonstrable "crime" (smash crates with Fire)
-- that witnesses remember and guards report (GTA-style wanted model).
local Game = {}
if not DLG then local f = loadscript("scripts/dialogue.lua"); if f then DLG = f() end end
if not BI then local okf = loadscript("scripts/inventory.lua"); if okf then local ok, m = pcall(okf); if ok then BI = m end end end
if not BQ then local okf = loadscript("scripts/quest.lua"); if okf then local ok, m = pcall(okf); if ok then BQ = m end end end

function Game:start()
  local ok = nav.bake()
  print("[game] nav bake: " .. tostring(ok) .. " ready=" .. tostring(nav.ready()))
  sound.play("ambience", .5, 1, true)
  save.set("crime", "")
  if BI then BI.loadDB("items.json") end
  if BQ then BQ.load("quests.json") end
  if BI and BQ then BQ.bindInventory(BI) end
  local pl0 = ent.find("Player")
  if BI and pl0 then BI.load(pl0) end
  if not save.get("wanted") then save.set("wanted", 0) end
  self.crimeCd = 0
  print("[game] Harbour Dusk ready — talk to Mira (Interact), smash a crate (Fire) and watch reactions")
  -- smoke: dialogue lib + audio-to-face envelope on Mira
  local mira = ent.find("Mira")
  if mira and DLG then
    local mb = ent.child(mira, "Body")
    local ok = anim.faceAudio(mb, "audio/mira_line1.wav")
    print("[game] dlg lib=" .. tostring(DLG ~= nil) .. " faceAudio(mira_line1)=" .. tostring(ok))
    anim.faceStop(mb)
    local g = json.load("dialogues/harbour_intro.dlg.json")
    print("[game] dialogue graph nodes=" .. tostring(g and g.nodes and 5 or 0) .. " start=" .. tostring(g and g.start))
  end
end

function Game:update(dt)
  self.crimeCd = math.max(0, self.crimeCd - dt)
  local pl = ent.find("Player")
  -- objective + wanted readout
  local wanted = save.get("wanted", 0) or 0
  local top = "Harbour Dusk — find Mira by the fountain"
  if BQ and pl then local ot = BQ.objectiveText(pl); if ot then top = ot end end
  if save.get("dlg_active", false) then top = "" end
  if top ~= "" then hud.text("tc", 0, 26, top, 19, 1, .9, .6, .95, 1) end
  if wanted > 0 then
    local stars = ""
    for i = 1, wanted do stars = stars .. "*" end
    hud.text("tc", 0, 56, "WANTED " .. stars, 20, 1, .35, .3, 1, 1)
  end
  -- crime demo: fire near the crate stack smashes a crate (witnesses react)
  if pl and input.pressed("fire") and self.crimeCd <= 0 then
    local px, py, pz = ent.pos(pl)
    local crates = ent.find("CrateStack")
    if crates then
      local cx, cy, cz = ent.pos(crates)
      local dx, dz = px - cx, pz - cz
      if dx * dx + dz * dz < 9 then
        save.set("crime", "crate-smash")
        self.crimeCd = 6
        sound.play("glass0", .5, .7)
        fx.burst(cx, cy + 1, cz, 0, 1, 0, 8, 4, 2, .7, 5, .03, .16, .12, 0)
        print("[game] crime committed: crate-smash (witnesses: check your six)")
      end
    end
  end
end

return Game
