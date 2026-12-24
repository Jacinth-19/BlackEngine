-- npc.lua — GTA-flavoured NPC brain for entities with an "NPC Brain" component.
-- Traits (temper/kindness/courage/curiosity) + memory of witnessed crimes +
-- witness-driven reporting (raises save "wanted") + greeting barks + dialogue
-- triggers + distance LOD tiers. Movement rides the navmesh crowd agents.
local Npc = {}
if not DLG then local f = loadscript("scripts/dialogue.lua"); if f then DLG = f() end end

local BARKS = {
  Villager = { "Morning.", "Mind the puddles.", "Heard the bell?", "Fine day for the ferry.", "Don't mind me." },
  Guard = { "Keep it peaceful, friend.", "Gate locks at dusk.", "No trouble on the quay." },
  Merchant = { "Fresh lamp oil! Cheap!", "Best crates in the harbour!", "Buy now, sail tonight!" },
}
local S = {}
local function wrap(a) return (a + math.pi) % (2 * math.pi) - math.pi end
local function d2(ax, az, bx, bz) local dx, dz = ax - bx, az - bz; return dx * dx + dz * dz end
local function los(a, b)
  local ax, ay, az = ent.pos(a); local bx, by, bz = ent.pos(b)
  local hit = rt.raycast(ax, ay + 1.4, az, bx - ax, 0, bz - az)
  return hit == nil
end

function Npc:start()
  local me = self.entity
  self.body = ent.child(me, "Body") or me
  local st = {
    temper = ent.get(me, "NPC Brain", "Temper") or .5,
    kindness = ent.get(me, "NPC Brain", "Kindness") or .5,
    courage = ent.get(me, "NPC Brain", "Courage") or .5,
    curiosity = ent.get(me, "NPC Brain", "Curiosity") or .5,
    sociability = ent.get(me, "NPC Brain", "Sociability") or .5,
    talkativeness = ent.get(me, "NPC Brain", "Talkativeness") or .5,
    perception = ent.get(me, "NPC Brain", "Perception") or 1,
    role = ({ [0] = "Villager", [1] = "Guard", [2] = "Merchant" })[ent.get(me, "NPC Brain", "Role")] or ent.get(me, "NPC Brain", "Role") or "Villager",
    wander = ent.get(me, "NPC Brain", "Wander radius") or 14,
    dlgFile = ent.get(me, "NPC Brain", "Dialogue file") or "",
    state = "wander", t = math.random() * 4, frame = 0, barkT = 0, bark = "", helloRoll = math.random(), barkCd = 3 + math.random() * 6,
    seen = {}, met = false, px = 0, pz = 0, face = 0, saidHello = false,
  }
  st.home = { ent.pos(me) }
  local x, y, z = ent.pos(me)
  st.px, st.pz = x, z
  st.agent = nav.agentAdd(x, y, z, .38, 1.7, (st.role == "Guard") and 3.2 or 1.5)
  st.target = nil
  S[me] = st
  print("[npc] " .. ent.name(me) .. " role=" .. tostring(st.role) .. " agent=" .. tostring(st.agent))
end

function Npc:stop()
  local st = S[self.entity]
  if st and st.agent then nav.agentRemove(st.agent) end
  S[self.entity] = nil
end

function Npc:pickTarget(me, st)
  local hx, hz = st.home[1], st.home[3]
  for tries = 1, 8 do
    local a, r = math.random() * 6.283, st.wander * (0.3 + math.random() * 0.7) * (0.45 + st.curiosity * 0.8) -- curiosity stretches the leash
    local tx, tz = hx + math.cos(a) * r, hz + math.sin(a) * r
    if tx <= -17 or tx >= 17 or tz <= -12.5 or tz >= 17 then
      -- outside the plaza: bias back toward home ground
      tx, tz = hx + math.cos(a) * r * .3, hz + math.sin(a) * r * .3
    end
    local blocked = false
    for _, b in ipairs({ { -15, 13, 8 }, { 16, 14, 8 }, { 13, -7, 3.2 }, { 0, 1, 3.4 }, { 0, 18, 20 } }) do
      local dx, dz = tx - b[1], tz - b[2]
      if dx * dx + dz * dz < b[3] * b[3] then blocked = true end
    end
    local nx, ny, nz = nav.nearest(tx, 0, tz)
    if not blocked and nx and ny and ny < 1.2 then nav.agentTarget(st.agent, tx, 0, tz); st.target = { tx, tz }; return end
  end
  nav.agentTarget(st.agent, hx, 0, hz); st.target = { hx, hz }
end

function Npc:update(dt)
  local me = self.entity
  local st = S[me]
  if not st or st.agent < 0 then return end
  local body = self.body
  -- follow crowd agent; derive velocity for the animator
  local ax, ay, az = nav.agentPos(st.agent)
  local vx = dt > 0 and (ax - st.px) / dt or 0
  local vz = dt > 0 and (az - st.pz) / dt or 0
  ent.set_pos(me, ax, ay, az)
  st.px, st.pz = ax, az
  local speed = math.sqrt(vx * vx + vz * vz)
  local pl = ent.find("Player")
  local ppx, ppz = 1e9, 1e9
  if pl then ppx, _, ppz = ent.pos(pl) end
  local dP2 = d2(ax, az, ppx, ppz)
  -- steering layer: gentle separation so neighbours and the player never overlap
  local sox, soz = 0, 0
  for other, ost in pairs(S) do
    if other ~= me then
      local dx, dz = ax - ost.px, az - ost.pz
      local dd = dx * dx + dz * dz
      if dd > .0001 and dd < 1.69 then local w = (1.3 - math.sqrt(dd)) * .9; sox = sox + dx / math.sqrt(dd) * w; soz = soz + dz / math.sqrt(dd) * w end
    end
  end
  if dP2 > .0001 and dP2 < 1.44 then local w = (1.2 - math.sqrt(dP2)) * .9; sox = sox + (ax - ppx) / math.sqrt(dP2) * w; soz = soz + (az - ppz) / math.sqrt(dP2) * w end
  if sox ~= 0 or soz ~= 0 then ent.set_pos(me, ax + sox * dt, ay, az + soz * dt) end
  local wantFace = st.face
  if speed > .25 then wantFace = math.atan(vx, vz)
  elseif dP2 < 16 * (0.4 + st.curiosity * 1.4) then wantFace = math.atan(ppx - ax, ppz - az) end -- curious NPCs track you from farther
  local _, ry = ent.rot(me)
  st.face = st.face + wrap(wantFace - st.face) * (1 - math.exp(-8 * dt))
  ent.set_rot(me, 0, math.deg(st.face), 0)
  local s, c = math.sin(st.face), math.cos(st.face)
  anim.move(body, vx * s + vz * c, vz * s - vx * c, true, 0)
  if st.barkT > 0 then
    st.barkT = st.barkT - dt
    local sx, sy = cam.project(ax, ay + 2.1, az)
    if sx then hud.text("tl", sx, sy, st.bark, 16, 1, 1, 1, math.min(1, st.barkT), 1) end
  end
  -- LOD: full brain near, tick every 3rd frame mid-range, dormant far
  local tier = dP2 < 484 and 1 or dP2 < 3025 and 3 or 0
  st.frame = st.frame + 1
  if tier == 0 or (st.frame % tier) ~= 0 then return end
  local tdt = dt * tier
  st.t = st.t - tdt
  local crime = save.get("crime", "")
  -- witness model: seen it, remember it (kindness/courage decide what happens next)
  if crime ~= "" and dP2 < 400 * st.perception * st.perception and los(me, pl) then st.seen[crime] = (st.seen[crime] or 0) + tdt end
  for kind, seenT in pairs(st.seen) do
    if seenT > math.max(.45, math.min(2.6, 1.2 / math.max(st.perception, .35))) then -- sharper eyes commit sooner
      st.seen[kind] = nil
      if st.courage > .55 or (st.courage > .45 and st.sociability > .7) then -- brave, or a busybody who tells the guard
        -- report: hurry to the guard post; the harbour "wanted" level rises
        local gp = ent.find("GuardPost")
        if gp then local gx, _, gz = ent.pos(gp); nav.agentTarget(st.agent, gx, 0, gz); st.state = "report" end
      elseif st.temper > .7 then
        anim.play(body, "headShake", 1)
        st.bark, st.barkT = "Hey! Watch it!", 2.4
        st.state = "confront"
      else
        local hx, hz = st.home[1], st.home[3]
        nav.agentTarget(st.agent, hx + (ax - ppx) * 1.6, 0, hz + (az - ppz) * 1.6)
        st.state = "flee"
      end
      print("[npc] " .. ent.name(me) .. " witnessed " .. kind .. " -> " .. st.state)
    end
  end
  if st.state == "report" then
    local gp = ent.find("GuardPost")
    if gp then local gx, _, gz = ent.pos(gp); if d2(ax, az, gx, gz) < 4 then
      save.set("wanted", math.min(3, (save.get("wanted", 0) or 0) + 1))
      save.set("crime", "")
      st.state, st.t = "wander", 0
      print("[npc] report filed; wanted=" .. tostring(save.get("wanted", 0)))
    end end
  elseif st.t <= 0 then
    st.t = 2 + math.random() * 5
    if st.state == "flee" or st.state == "confront" then st.state = "wander" end
    if st.state == "wander" then self:pickTarget(me, st) end
  end
  -- greetings + dialogue
  if dP2 < 6.3 and not st.saidHello then
    st.saidHello = true
    st.memoryKind = (st.memoryKind or st.kindness)
    local greetP = math.min(1, st.sociability * .75 + st.kindness * .25)
    if st.helloRoll <= greetP then -- reserved personalities skip the greeting (re-rolled when you leave)
      local barks = BARKS[st.role] or BARKS.Villager
      st.bark, st.barkT = barks[math.random(#barks)], 2.6
      if st.kindness > .6 then anim.play(body, "agree", 1) end
    end
  end
  if dP2 > 36 then st.saidHello = false; st.helloRoll = math.random() end
  -- talkativeness: ambient barks while you linger nearby
  st.barkCd = (st.barkCd or 5) - tdt
  if st.barkCd <= 0 then
    st.barkCd = math.max(2, 14 - st.talkativeness * 10) + math.random() * 4
    if st.barkT <= 0 and dP2 < 144 and st.state == "wander" then
      local barks = BARKS[st.role] or BARKS.Villager
      st.bark, st.barkT = barks[math.random(#barks)], 2.2
    end
  end
  if dP2 < 5.3 and input.pressed("interact") and not save.get("dlg_active", false) and DLG and st.dlgFile ~= "" then
    local bySpeaker = {}
    for _, nm in ipairs({ "Mira", "Captain Rowe" }) do local e2 = ent.find(nm); if e2 then bySpeaker[nm] = ent.child(e2, "Body") or e2 end end
    save.set("dlg_active", true)
    self.dlg = DLG.play(ent.child(me, "Body") or me, st.dlgFile, bySpeaker)
    st.dlgEnt = me
    print("[npc] dialogue started at " .. ent.name(me))
  end
  if self.dlg then
    if not self.dlg:update(dt) then self.dlg = nil; save.set("dlg_active", false); print("[dlg] finished") end
  end
end

return Npc
