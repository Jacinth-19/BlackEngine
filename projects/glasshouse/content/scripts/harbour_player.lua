-- harbour_player.lua — third-person adventure controller for the Harbour scene.
-- Walk/run/sprint/jump shoulder camera, footstep audio, hair + spring setup,
-- and graceful hand-to-wall contact via anim.ikHand when close to a wall.
local Player = {}
local WALK, RUN, SPRINT = 1.7, 4.0, 5.8
local function clamp(v, a, b) return math.max(a, math.min(b, v)) end
local function wrap(a) return (a + math.pi) % (2 * math.pi) - math.pi end
local function mix(a, b, k, dt) return a + (b - a) * (1 - math.exp(-k * dt)) end

function Player:start()
  local me = self.entity
  self.body = ent.child(me, "Body")
  local _, ry = ent.rot(me)
  self.yaw, self.pitch, self.face = math.rad(ry), 0.12, math.rad(ry)
  self.step, self.air = 0, 0
  -- secondary motion: spring bones (auto) + body sway, and verlet hair strands
  anim.springs(self.body, "", .9, 10, 1, .6)
  anim.hair(self.body, 30, .34, .23, .15, .1)
  print("[player] harbour controller ready at " .. table.concat({ent.pos(me)}, ","))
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
  -- footsteps on phase flips
  local half = math.floor(anim.phase(self.body) * 2)
  if half ~= self.step then
    self.step = half
    if grounded and (vx * vx + vz * vz) > .8 then sound.play("step" .. math.random(0, 3), .12, .9 + math.random() * .2) end
  end
  -- graceful wall contact: right hand reaches to a wall just ahead-right
  local px, py, pz = ent.pos(me)
  local f2x, f2z = math.sin(self.yaw + .5), math.cos(self.yaw + .5)
  local hit = rt.raycast(px + f2x * .3, py + 1.35, pz + f2z * .3, f2x, 0, f2z)
  if hit and hit.dist < .95 then
    anim.ikHand(self.body, "R", hit.x, hit.y, hit.z, clamp(1 - hit.dist, 0, 1))
  else
    anim.ikHand(self.body, "R", 0, 0, 0, 0)
  end
  -- shoulder camera
  local cp = math.cos(self.pitch)
  local bx, by, bz = -math.sin(self.yaw) * cp, math.sin(self.pitch), -math.cos(self.yaw) * cp
  cam.set(px + bx * 4.4, py + 1.7 + by * 4.4, pz + bz * 4.4, px + math.sin(self.yaw) * 2, py + 1.35, pz + math.cos(self.yaw) * 2)
end

return Player
