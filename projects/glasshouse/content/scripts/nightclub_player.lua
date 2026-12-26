-- nightclub_player.lua — walkaround controller for Club Mirage.
-- Adapted from the harbour third-person controller: mouse-look shoulder
-- camera, walk/run/sprint/jump, plus room bounds and simple prop blocking
-- (stage, bar, sofas) so you stay inside the club.
local Player = {}
local WALK, RUN, SPRINT = 1.7, 4.0, 5.8
local function clamp(v, a, b) return math.max(a, math.min(b, v)) end
local function wrap(a) return (a + math.pi) % (2 * math.pi) - math.pi end

function Player:start()
  local me = self.entity
  self.body = ent.child(me, "Body")
  local _, ry = ent.rot(me)
  self.yaw, self.pitch, self.face = math.rad(ry), 0.12, math.rad(ry)
  self.air = 0
  print("[player] nightclub controller ready")
end

function Player:update(dt)
  local me = self.entity
  local lx, ly = input.look()
  self.yaw = wrap(self.yaw - lx)
  self.pitch = clamp(self.pitch + ly, -0.35, 1.05)
  local mx, my = input.move()
  local len = math.sqrt(mx * mx + my * my)
  if len > 1 then mx, my, len = mx / len, my / len, 1 end
  local sprint = input.down("sprint") and my > .3
  local speed = sprint and SPRINT or (len < .55 and len > .01 and WALK or RUN)
  local fx, fz = math.sin(self.yaw), math.cos(self.yaw)
  local wx, wz = (fx * my - fz * mx) * speed, (fz * my + fx * mx) * speed
  local grounded = char.grounded(me)
  char.move(me, wx, wz, input.pressed("jump") and grounded and 6.2 or 0)
  local want = self.face
  if len > .1 then want = math.atan(wx, wz) end
  self.face = wrap(self.face + wrap(want - self.face) * (1 - math.exp(-10 * dt)))
  ent.set_rot(me, 0, math.deg(self.face), 0)
  local vx, vy, vz = char.velocity(me)
  local s, c = math.sin(self.face), math.cos(self.face)
  self.air = grounded and 0 or self.air + dt
  anim.move(self.body, vx * s + vz * c, vz * s - vx * c, self.air < .12, vy)
  -- stay inside the club: room bounds + simple prop blocking
  local px, py, pz = ent.pos(me)
  px = clamp(px, -12.2, 12.2); pz = clamp(pz, -9.2, 9.3)
  if pz < -5.15 and math.abs(px) < 6.4 and py < .45 then pz = -5.15 end -- stage front
  if px > 10.35 and pz > -3 and pz < 5 then px = 10.35 end -- bar counter
  if px < -8.9 and ((pz > -2.4 and pz < 0) or (pz > 1.4 and pz < 3.8)) then px = -8.9 end -- sofas
  ent.set_pos(me, px, py, pz)
  -- shoulder camera
  local cp = math.cos(self.pitch)
  local bx, by, bz = -math.sin(self.yaw) * cp, math.sin(self.pitch), -math.cos(self.yaw) * cp
  cam.set(px + bx * 4.4, py + 1.7 + by * 4.4, pz + bz * 4.4, px + math.sin(self.yaw) * 2, py + 1.35, pz + math.cos(self.yaw) * 2)
end

return Player
