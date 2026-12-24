-- Waves, bolts, pickups, score and the scoreboard.
local Game = {}

local WAVES = { { 3, 3.0, 2 }, { 4, 2.7, 3 }, { 6, 2.4, 3 }, { 7, 2.1, 3 }, { 9, 1.8, 4 } }

function Game:start()
  self.player = ent.find("Player")
  self.spawns = ent.all("Spawn")
  self.bolts, self.pickups = {}, {}
  self.wave, self.alive, self.queue, self.wait = 0, 0, 0, 3.5
  self.score, self.shown, self.combo, self.combo_t, self.glass = 0, 0, 0, 0, 0
  self.panes = #ent.all("Glass")
  self.banner, self.banner_t, self.sub = "GLASSHOUSE", 3.4, "Clear the sentinels"
  self.time = 0
  sound.play("ambience", 0.35, 1, true)
end

function Game:say(text, sub, t)
  self.banner, self.sub, self.banner_t = text, sub or "", t or 2.6
end

function Game:next_wave()
  self.wave = self.wave + 1
  local w = WAVES[self.wave]
  self.queue, self.spawn_t = w[1], 0
  self:say("WAVE " .. self.wave, w[1] .. " sentinels")
  sound.play("wave", 0.5, 1)
end

function Game:spawn_one()
  local px, _, pz = ent.pos(self.player)
  local best_s, best_d = nil, -1
  for _ = 1, 4 do
    local s = self.spawns[math.random(#self.spawns)]
    local x, _, z = ent.pos(s)
    local d = math.min(16, math.sqrt((x - px) ^ 2 + (z - pz) ^ 2)) + math.random() * 4
    if d > best_d then best_s, best_d = s, d end
  end
  local x, y, z = ent.pos(best_s)
  local d = ent.spawn("Drone", x, y, z)
  self.tune = self.tune or {}
  self.tune[#self.tune + 1] = d
  self.alive, self.queue = self.alive + 1, self.queue - 1
  fx.burst(x, y, z, 0, 0, 0, 22, 1, 3, 4, 4, 0.6, 0.05, 1, 0)
  fx.light(x, y, z, 4, 14, 16, 7, 0.4)
  sound.play("spawn", 0.4, 1)
end

function Game:add(points, label)
  self.combo = self.combo_t > 0 and math.min(self.combo + 1, 9) or 1
  self.combo_t = 3
  self.score = self.score + points * self.combo
  self.note, self.note_t = "+" .. points * self.combo .. "  " .. label, 1.1
end

function Game:on_glass()
  self.glass = self.glass + 1
  self:add(25, "Window")
end

function Game:on_drone_down(x, y, z)
  self.alive = self.alive - 1
  self:add(100, "Sentinel")
  if math.random() < 0.4 then
    local p = ent.spawn("Pickup", x, math.max(0.6, y - 0.4), z)
    self.pickups[#self.pickups + 1] = { p, 12 }
  end
end

function Game:on_player_down()
  self.over, self.over_t = "down", 0
  self.best = game.store("best", math.max(game.store("best"), self.score))
  game.time_scale(0.35)
  sound.play("lose", 0.6, 1)
end

function Game:on_bolt(e, dx, dy, dz, owner)
  self.bolts[#self.bolts + 1] = { e = e, d = { dx, dy, dz }, owner = owner, life = 3 }
end

function Game:step_bolts(dt)
  local px, py, pz = ent.pos(self.player)
  local i = 1
  while i <= #self.bolts do
    local b = self.bolts[i]
    local dead = not ent.alive(b.e)
    if not dead then
      local x, y, z = ent.local_pos(b.e)
      local d, len = b.d, 13 * dt
      b.life = b.life - dt
      local h = phys.ray(x, y, z, d[1], d[2], d[3], len + 0.05, b.owner)
      cloth.hit(x, y, z, d[1], d[2], d[3], len, 3)
      if h then
        if phys.is_glass(h.ent) then
          phys.shatter(h.ent, h.x, h.y, h.z, d[1], d[2], d[3], 5)
        else
          phys.impulse(h.ent, h.x, h.y, h.z, d[1] * 40, d[2] * 40, d[3] * 40)
          fx.burst(h.x, h.y, h.z, h.nx, h.ny, h.nz, 12, 4, 0.9, 0.7, 4, 0.4, 0.04, 0.9, 5)
          sound.play("impact", 0.3, 0.7)
        end
        dead = true
      else
        x, y, z = x + d[1] * len, y + d[2] * len, z + d[3] * len
        ent.set_pos(b.e, x, y, z)
        local cy = math.max(py + 0.2, math.min(py + 1.45, y))
        if (x - px) ^ 2 + (y - cy) ^ 2 + (z - pz) ^ 2 < 0.13 then
          ent.call(self.player, "on_hurt", 13)
          fx.burst(x, y, z, 0, 0, 0, 14, 4, 0.8, 0.6, 4, 0.4, 0.04, 1, 3)
          dead = true
        end
      end
      if b.life <= 0 then dead = true end
      if dead then ent.destroy(b.e) end
    end
    if dead then table.remove(self.bolts, i) else i = i + 1 end
  end
end

function Game:step_pickups(dt)
  local px, py, pz = ent.pos(self.player)
  for i = #self.pickups, 1, -1 do
    local p = self.pickups[i]
    p[2] = p[2] - dt
    local x, y, z = ent.pos(p[1])
    if y > 0.65 and not phys.ray(x, y, z, 0, -1, 0, 0.55) then ent.set_pos(p[1], x, y - 1.6 * dt, z) end
    ent.set_rot(p[1], 0, game.time() * 120, 45)
    local got = (x - px) ^ 2 + (z - pz) ^ 2 < 1 and math.abs(y - py - 0.7) < 1.2
    if got then
      ent.call(self.player, "on_heal", 30)
      sound.play("pickup", 0.55, 1)
      fx.burst(x, y, z, 0, 1, 0, 16, 0.8, 4, 2, 2.5, 0.7, 0.04, 1, -1)
    end
    if got or p[2] <= 0 then
      ent.destroy(p[1])
      table.remove(self.pickups, i)
    end
  end
end

function Game:update(dt)
  if input.pressed("pause") then self.paused = not self.paused; game.time_scale(self.paused and 0 or 1); if self.paused then self:say("PAUSED", "P / Esc to resume", 999) end end
  if self.paused then return end
  if self.tune then
    for _, d in ipairs(self.tune) do ent.call(d, "on_tune", WAVES[self.wave][2], WAVES[self.wave][3]) end
    if #self.tune > 0 then self.tuned = (self.tuned or 0) + 1 end
    if self.tuned and self.tuned > 1 then self.tune, self.tuned = nil, nil end
  end
  self:step_bolts(dt)
  self:step_pickups(dt)
  self.combo_t = self.combo_t - dt
  if self.over then
    self.over_t = self.over_t + dt
    if (self.over_t > 0.6 and input.pressed("fire")) or input.pressed("restart") then
      game.time_scale(1)
      game.restart()
    end
  else
    self.time = self.time + dt
    if self.queue > 0 then
      self.spawn_t = self.spawn_t - dt
      if self.spawn_t <= 0 and self.alive < 6 then self:spawn_one() self.spawn_t = 0.7 end
    elseif self.alive <= 0 then
      self.wait = self.wait - dt
      if self.wave == #WAVES then
        self.over, self.over_t = "won", 0
        self.score = self.score + math.max(0, math.floor(600 - self.time)) * 5
        self.best = game.store("best", math.max(game.store("best"), self.score))
        sound.play("win", 0.7, 1)
      elseif self.wait <= 0 then
        self.wait = 4
        self:next_wave()
      end
    end
  end
  self.shown = self.shown + (self.score - self.shown) * (1 - math.exp(-10 * dt))
  self:hud(dt)
end

function Game:hud(dt)
  local num = string.format("%d", math.floor(self.shown + 0.5))
  hud.text("tl", 36, 30, num, 40, 1, 1, 1, 1, 1)
  if self.combo_t > 0 and self.combo > 1 then
    hud.text("tl", 38, 78, "x" .. self.combo, 20, 1, 0.82, 0.4, math.min(1, self.combo_t), 1)
    hud.rect("tl", 70, 87, 60 * self.combo_t / 3, 4, 1, 0.82, 0.4, 0.9, 2)
  end
  hud.text("tr", -36, 32, hud.icon("window") .. "  " .. self.glass .. " / " .. self.panes, 20, 1, 1, 1, 0.9, 1)
  if self.wave > 0 and not self.over then
    hud.text("tc", 0, 30, "Wave " .. self.wave .. " of " .. #WAVES, 18, 1, 1, 1, 0.85, 1)
    local n = self.alive + self.queue
    for i = 1, n do hud.ring("tc", (i - (n + 1) / 2) * 20, 66, 5, 3, 1, 0.42, 0.3, 0.95) end
  end
  if self.note_t and self.note_t > 0 then
    self.note_t = self.note_t - dt
    hud.text("cc", 0, 78 + 14 * self.note_t, self.note, 20, 1, 1, 1, math.min(1, self.note_t * 2), 1)
  end
  -- arrows at the screen edge point to sentinels you cannot see
  local w, h = hud.size()
  for _, d in ipairs(ent.all("Drone")) do
    local x, y, z = ent.pos(d)
    local u, v, front = cam.project(x, y + 0.45, z)
    if not front or u < 0.02 or u > 0.98 then
      local px, _, pz = ent.pos(self.player)
      local side = (front and u > 0.5) or (not front and u < 0.5)
      hud.rect("cc", side and w / 2 - 26 or -w / 2 + 26, 0, 6, 46, 1, 0.42, 0.3, 0.9, 3)
    elseif not self.over then
      hud.rect("cc", (u - 0.5) * w, (v - 0.5) * h, 9, 9, 1, 0.42, 0.3, 0.95, 4.5)
    end
  end
  if self.banner_t > 0 and not self.over then
    self.banner_t = self.banner_t - dt
    local a = math.min(1, self.banner_t * 1.6)
    hud.text("cc", 0, -170, self.banner, 62, 1, 1, 1, a, 1)
    hud.text("cc", 0, -120, self.sub, 20, 1, 1, 1, a * 0.85)
  end
  if self.over then
    local a = math.min(1, self.over_t * 2)
    hud.rect("tl", 0, 0, w, h, 0, 0, 0, 0.5 * a)
    hud.text("cc", 0, -90, self.over == "won" and "HOUSE CLEARED" or "SHATTERED", 72, 1, 1, 1, a, 1)
    hud.text("cc", 0, -22, "Score " .. self.score .. "     Best " .. math.floor(self.best), 26, 1, 0.82, 0.4, a, 1)
    hud.text("cc", 0, 20, self.glass .. " of " .. self.panes .. " windows broken", 20, 1, 1, 1, a * 0.8)
    if self.over_t > 0.6 then hud.text("cc", 0, 80, input.touch() and "Tap fire to play again" or "Click to play again", 20, 1, 1, 1, 0.6 + 0.4 * math.sin(self.over_t * 5)) end
  end
end

return Game
