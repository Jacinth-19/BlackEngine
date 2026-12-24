-- Third person character: movement, shoulder camera, pistol, health.
local Player = {}

local WALK, RUN, SPRINT, AIM = 1.6, 4.2, 5.6, 2.1
local OUTFITS = { "models/petite_street.bmdl", "models/petite_casual.bmdl" }

local function clamp(v, a, b) return math.max(a, math.min(b, v)) end
local function wrap(a) return (a + math.pi) % (2 * math.pi) - math.pi end
local function mix(a, b, k, dt) return a + (b - a) * (1 - math.exp(-k * dt)) end

function Player:start()
  local me = self.entity
  self.body = ent.child(me, "Body")
  self.pistol = ent.find("Pistol")
  self.game = ent.find("Game")
  local _, ry = ent.rot(me)
  self.yaw, self.pitch, self.face = math.rad(ry), -0.05, math.rad(ry)
  self.hp, self.shown_hp, self.cool, self.ready, self.spread = 100, 100, 0, 0, 0
  self.zoom, self.step, self.hurt_t, self.hit_t, self.shake = 0, 0, 0, 0, 0
  self.since_hurt, self.air, self.side = 99, 0, 1
  local o = game.outfit()
  if o ~= "" then ent.set(self.body, "Model Instance", "Path", o) end
  anim.hold(self.body, 1)
end

function Player:look()
  local lx, ly = input.look()
  local k = self.zoom > 0.5 and 0.6 or 1
  self.yaw = wrap(self.yaw - lx * k)
  self.pitch = clamp(self.pitch - ly * k, -1.15, 1.1)
end

function Player:forward()
  local cp = math.cos(self.pitch)
  return math.sin(self.yaw) * cp, math.sin(self.pitch), math.cos(self.yaw) * cp
end

function Player:update(dt)
  local me = self.entity
  self.since_hurt = self.since_hurt + dt
  self.shake = mix(self.shake, 0, 9, dt)
  if self.dead then
    char.move(me, 0, 0)
    anim.move(self.body, 0, 0, true, 0)
    anim.aim(self.body, 0, 0, 0)
    self:hud()
    return
  end
  self:look()
  if input.pressed("outfit") then
    local now = ent.get(self.body, "Model Instance", "Path")
    local to = now == OUTFITS[1] and OUTFITS[2] or OUTFITS[1]
    ent.set(self.body, "Model Instance", "Path", to)
    game.outfit(to)
    sound.play("pickup", 0.4, 0.8)
  end

  local mx, my = input.move()
  local len = math.sqrt(mx * mx + my * my)
  if len > 1 then mx, my, len = mx / len, my / len, 1 end
  local aiming = input.down("aim")
  local sprint = input.down("sprint") and my > 0.3 and not aiming and self.ready < 1.6
  local speed = aiming and AIM or sprint and SPRINT or RUN
  if len < 0.55 and not aiming then speed = WALK / math.max(len, 0.3) end
  local fx, fz = math.sin(self.yaw), math.cos(self.yaw)
  local wx, wz = (fx * my - fz * mx) * speed, (fz * my + fx * mx) * speed
  char.move(me, wx, wz, input.pressed("jump") and char.grounded(me) and 6.6 or 0)
  if input.pressed("jump") and char.grounded(me) then sound.play("jump", 0.35, 1) end

  -- shooting raises the pistol for a moment; otherwise she faces where she runs
  self.cool, self.ready = self.cool - dt, self.ready - dt
  if aiming then self.ready = math.max(self.ready, 0.25) end
  if input.down("fire") then self.ready = 1.8 end
  local want = self.face
  if self.ready > 0 then want = self.yaw
  elseif len > 0.1 then want = math.atan(wx, wz) end
  self.face = wrap(self.face + wrap(want - self.face) * (1 - math.exp(-(self.ready > 0 and 18 or 10) * dt)))
  ent.set_rot(me, 0, math.deg(self.face), 0)

  local vx, vy, vz = char.velocity(me)
  local s, c = math.sin(self.face), math.cos(self.face)
  local ground = char.grounded(me)
  self.air = ground and 0 or self.air + dt
  anim.move(self.body, vx * s + vz * c, vz * s - vx * c, self.air < 0.12, vy)
  anim.aim(self.body, self.ready > 0 and 1 or 0, clamp(wrap(self.yaw - self.face), -1.2, 1.2), self.pitch)

  local half = math.floor(anim.phase(self.body) * 2)
  if half ~= self.step then
    self.step = half
    if ground and vx * vx + vz * vz > 0.6 then
      sound.play("step" .. math.random(0, 3), clamp((vx * vx + vz * vz) / 70, 0.05, 0.3), 0.9 + math.random() * 0.2)
    end
  end
  self.spread = mix(self.spread, aiming and 0.002 or 0.012 + 0.002 * math.sqrt(vx * vx + vz * vz), 10, dt)
  if input.down("fire") and self.cool <= 0 and anim.aim_weight(self.body) > 0.75 then self:shoot() end

  if self.since_hurt > 5 and self.hp < 100 then self.hp = math.min(100, self.hp + 9 * dt) end
  local _, py = ent.pos(me)
  if py < -12 then self:on_hurt(999) end
  self:hud()
end

function Player:shoot()
  self.cool = 0.17
  self.shake = 0.5
  anim.kick(self.body, 1)
  sound.play("shot", 0.55, 0.94 + math.random() * 0.12)
  local dx, dy, dz = self:forward()
  dx = dx + (math.random() - 0.5) * 2 * self.spread
  dy = dy + (math.random() - 0.5) * 2 * self.spread
  dz = dz + (math.random() - 0.5) * 2 * self.spread
  local mx, my, mz = ent.point(self.pistol, 0, 0.045, 0.2)
  fx.light(mx, my, mz, 14, 9, 4, 6, 0.07)
  fx.burst(mx, my, mz, dx, dy, dz, 5, 4, 2.2, 0.8, 5, 0.09, 0.035, 0.25, 0)
  -- the ray starts level with the player so nothing behind her can block it
  local cx, cy, cz = self.cx or mx, self.cy or my, self.cz or mz
  local skip = self.dist or 0
  local ox, oy, oz = cx + dx * skip, cy + dy * skip, cz + dz * skip
  local ex, ey, ez = ox + dx * 90, oy + dy * 90, oz + dz * 90
  cloth.hit(ox, oy, oz, dx, dy, dz, 60, 5)
  for _ = 1, 5 do
    local h = phys.ray(ox, oy, oz, dx, dy, dz, 90)
    if not h then break end
    ex, ey, ez = h.x, h.y, h.z
    if phys.is_glass(h.ent) then
      phys.shatter(h.ent, h.x, h.y, h.z, dx, dy, dz, 4.5)
      ent.call(self.game, "on_glass")
      ox, oy, oz = h.x + dx * 0.05, h.y + dy * 0.05, h.z + dz * 0.05
    else
      phys.impulse(h.ent, h.x, h.y, h.z, dx * 34, dy * 34, dz * 34)
      if ent.call(h.ent, "on_hit", 1, h.x, h.y, h.z) then
        self.hit_t = 0.18
        fx.burst(h.x, h.y, h.z, h.nx, h.ny, h.nz, 9, 1, 3.4, 4, 5, 0.3, 0.03, 0.8, 3)
      else
        fx.burst(h.x, h.y, h.z, h.nx, h.ny, h.nz, 8, 1.8, 1.4, 0.9, 3.2, 0.35, 0.022, 0.8, 8)
        fx.light(h.x + h.nx * 0.1, h.y + h.ny * 0.1, h.z + h.nz * 0.1, 3, 2, 1, 2, 0.05)
        sound.play("impact", 0.25, 0.85 + math.random() * 0.4)
      end
      break
    end
  end
  fx.tracer(mx, my, mz, ex, ey, ez, 3.2, 2.2, 1.0, 0.06, 0.014)
end

function Player:on_hurt(amount)
  if self.dead then return end
  self.hp, self.hurt_t, self.since_hurt, self.shake = self.hp - amount, 0.5, 0, 1
  sound.play("hurt", 0.6, 0.95 + math.random() * 0.1)
  if self.hp <= 0 then
    self.hp, self.dead = 0, true
    anim.hold(self.body, 0)
    anim.play(self.body, "sad_pose")
    ent.call(self.game, "on_player_down")
  end
end

function Player:on_heal(amount)
  self.hp = math.min(100, self.hp + amount)
end

function Player:late_update(dt)
  -- shoulder camera with a wall probe that ignores window glass
  local px, py, pz = ent.pos(self.entity)
  self.zoom = mix(self.zoom, (input.down("aim") and not self.dead) and 1 or 0, 13, dt)
  self.py = mix(self.py or py, py, 16, dt)
  local fx_, fy, fz = self:forward()
  local rx, rz = -math.cos(self.yaw), math.sin(self.yaw)
  local off = 0.42 + 0.06 * self.zoom
  local hx, hy, hz = px + rx * off, self.py + 1.42, pz + rz * off
  local want = 2.75 - 1.45 * self.zoom
  local reach, from = want, 0
  for _ = 1, 4 do
    local h = phys.ray(hx - fx_ * from, hy - fy * from, hz - fz * from, -fx_, -fy, -fz, want - from + 0.2)
    if not h then break end
    if phys.is_glass(h.ent) then from = from + h.t + 0.05
    else reach = math.max(0.25, from + h.t - 0.2) break end
  end
  self.dist = reach < (self.dist or want) and reach or mix(self.dist or want, reach, 7, dt)
  local d = self.dist
  local jx = (math.random() - 0.5) * 0.02 * self.shake
  local jy = (math.random() - 0.5) * 0.02 * self.shake
  self.cx, self.cy, self.cz = hx - fx_ * d + jx, hy - fy * d + jy, hz - fz * d
  cam.set(self.cx, self.cy, self.cz, self.cx + fx_, self.cy + fy, self.cz + fz, 62 - 17 * self.zoom)
  self.hit_t, self.hurt_t = self.hit_t - dt, self.hurt_t - dt
  self.shown_hp = mix(self.shown_hp, self.hp, 9, dt)
end

function Player:hud()
  local w, h = hud.size()
  if self.hurt_t > 0 then hud.rect("tl", 0, 0, w, h, 0.8, 0.05, 0.05, self.hurt_t * 0.45) end
  if self.dead then return end
  local gap = 5 + self.spread * 900
  local r, g, b = 1, 1, 1
  if self.hit_t > 0 then r, g, b = 0.45, 1, 0.95 end
  hud.rect("cc", -gap - 4, 0, 8, 2, r, g, b, 0.9)
  hud.rect("cc", gap + 4, 0, 8, 2, r, g, b, 0.9)
  hud.rect("cc", 0, -gap - 4, 2, 8, r, g, b, 0.9)
  hud.rect("cc", 0, gap + 4, 2, 8, r, g, b, 0.9)
  local x, y = input.touch() and 330 or 36, -40
  local low = self.hp < 30
  hud.text("bl", x, y + 7, hud.icon("heart"), 26, 1, low and 0.3 or 1, low and 0.3 or 1, 1, 1)
  hud.rect("bl", x + 38, y - 2, 210, 10, 0, 0, 0, 0.45, 5)
  local v = clamp(self.shown_hp / 100, 0, 1)
  if v > 0.02 then hud.rect("bl", x + 38, y - 2, 210 * v, 10, low and 1 or 0.92, low and 0.3 or 0.95, low and 0.3 or 0.96, 0.95, 5) end
end

return Player
