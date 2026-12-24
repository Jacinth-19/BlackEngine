-- Sentinel: circles the player, charges, fires. Glass blocks its shots until it breaks.
local Drone = {}

local function mix(a, b, k, dt) return a + (b - a) * (1 - math.exp(-k * dt)) end

function Drone:start()
  self.player = ent.find("Player")
  self.game = ent.find("Game")
  self.eye = ent.child(self.entity, "Eye")
  self.ring = ent.child(self.entity, "Ring")
  self.hp = 3
  self.t = math.random() * 10
  self.side = math.random() < 0.5 and -1 or 1
  self.range = 6 + math.random() * 4
  self.vx, self.vy, self.vz = 0, 0, 0
  self.reload, self.charge = 1.6 + math.random() * 2, 0
  self.roll = 0
end

function Drone:on_tune(rate, hp)
  self.rate, self.hp = rate, hp
end

function Drone:update(dt)
  if dt <= 0 or not self.player then return end
  self.t = self.t + dt
  local x, y, z = ent.pos(self.entity)
  local px, py, pz = ent.pos(self.player)
  py = py + 1.05
  local dx, dy, dz = px - x, py - y, pz - z
  local dist = math.sqrt(dx * dx + dy * dy + dz * dz)
  local nx, ny, nz = dx / dist, dy / dist, dz / dist
  local flat = math.max(0.01, math.sqrt(nx * nx + nz * nz))
  local fx_, fz = nx / flat, nz / flat

  if math.sin(self.t * 0.37) > 0.995 then self.side = -self.side end
  local push = math.max(-1, math.min(1, (dist - self.range) * 0.5))
  local slow = self.charge > 0 and 0.35 or 1
  local wx = (fx_ * push * 3.2 + fz * self.side * 2.1) * slow
  local wz = (fz * push * 3.2 - fx_ * self.side * 2.1) * slow
  local wy = (py + 0.75 + math.sin(self.t * 1.3) * 0.5 - y) * 1.6
  self.vx, self.vy, self.vz = mix(self.vx, wx, 3, dt), mix(self.vy, wy, 3, dt), mix(self.vz, wz, 3, dt)

  -- steer away from anything solid ahead
  local sp = math.sqrt(self.vx ^ 2 + self.vy ^ 2 + self.vz ^ 2)
  if sp > 0.2 then
    local h = phys.ray(x, y, z, self.vx / sp, self.vy / sp, self.vz / sp, 0.55 + sp * 0.35, self.entity)
    if h then
      local k = self.vx * h.nx + self.vy * h.ny + self.vz * h.nz
      if k < 0 then
        self.vx, self.vy, self.vz = self.vx - h.nx * k * 1.4, self.vy - h.ny * k * 1.4 + 1.2 * dt, self.vz - h.nz * k * 1.4
        self.side = -self.side
      end
    end
  end
  ent.set_pos(self.entity, x + self.vx * dt, math.max(0.6, y + self.vy * dt), z + self.vz * dt)
  self.roll = mix(self.roll, -self.side * 14 * slow, 4, dt)
  ent.set_rot(self.entity, math.deg(math.asin(-ny)), math.deg(math.atan(nx, nz)), self.roll)

  self.reload = self.reload - dt
  if self.charge > 0 then
    self.charge = self.charge - dt
    local k = 1 - self.charge / 0.65
    ent.set(self.eye, "Mesh", "Glow", 5 + 22 * k)
    ent.set_rot(self.ring, 0, 0, self.t * 240 + k * 400)
    if self.charge <= 0 then self:fire(x, y, z, nx, ny, nz) end
  else
    ent.set_rot(self.ring, 0, 0, self.t * 90)
    if self.reload <= 0 and dist < 26 then
      self.charge = 0.65
      sound.play("charge", 0.22, 0.9 + math.random() * 0.2)
    end
  end
end

function Drone:fire(x, y, z, nx, ny, nz)
  self.reload = (self.rate or 2.6) * (0.75 + math.random() * 0.5)
  ent.set(self.eye, "Mesh", "Glow", 5)
  local b = ent.spawn("Bolt", x + nx * 0.5, y + ny * 0.5, z + nz * 0.5)
  self.bolts = b
  local s = 0.05
  ent.call(self.game, "on_bolt", b, nx + (math.random() - 0.5) * s, ny + (math.random() - 0.5) * s, nz + (math.random() - 0.5) * s, self.entity)
  fx.light(x + nx * 0.6, y, z + nz * 0.6, 9, 2, 1.5, 4, 0.1)
  sound.play("bolt", 0.35, 0.9 + math.random() * 0.2)
end

function Drone:on_hit(damage)
  if self.gone then return true end
  self.hp = self.hp - damage
  ent.flash(self.entity, 1)
  self.vx, self.vz = self.vx * -0.4, self.vz * -0.4
  sound.play("metal", 0.4, 0.9 + math.random() * 0.25)
  if self.hp <= 0 then self:explode() end
  return true
end

function Drone:explode()
  self.gone = true
  local x, y, z = ent.pos(self.entity)
  fx.burst(x, y, z, 0, 0, 0, 34, 6, 2.6, 0.8, 7, 0.7, 0.05, 1, 6)
  fx.burst(x, y, z, 0, 1, 0, 14, 1.2, 1.3, 1.5, 3, 1.1, 0.09, 1, -0.6)
  fx.light(x, y, z, 26, 12, 5, 9, 0.28)
  sound.play("explode", 0.7, 0.9 + math.random() * 0.2)
  for i = 1, 4 do
    local s = ent.spawn("Scrap", x + (math.random() - 0.5) * 0.3, y, z + (math.random() - 0.5) * 0.3)
    ent.set_rot(s, math.random() * 360, math.random() * 360, 0)
  end
  cloth.blast(x, y, z, 3.5, 7)
  -- the blast takes nearby windows with it
  for _, g in ipairs(ent.all("Glass")) do
    local gx, gy, gz = ent.pos(g)
    local dx, dy, dz = gx - x, gy - y, gz - z
    if dx * dx + dy * dy + dz * dz < 5 and phys.shatter(g, x, y, z, dx, dy, dz, 5) then ent.call(self.game, "on_glass") end
  end
  ent.call(self.game, "on_drone_down", x, y, z)
  ent.destroy(self.entity)
end

return Drone
