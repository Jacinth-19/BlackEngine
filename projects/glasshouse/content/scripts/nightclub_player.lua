-- nightclub_player.lua — walkaround controller for Club Mirage.
-- Third-person controller (mouse-look shoulder camera, walk/run/sprint/jump,
-- room bounds + prop blocking) plus club interactions on the interact key:
--   * on the dance floor  -> dance in place to the beat (sway + bounce)
--   * at the bar          -> order a drink (glass in hand, clink sound)
local Player = {}
local WALK, RUN, SPRINT = 1.7, 4.0, 5.8
local BEAT = 60.0 / 128.0
local function clamp(v, a, b) return math.max(a, math.min(b, v)) end
local function wrap(a) return (a + math.pi) % (2 * math.pi) - math.pi end

function Player:start()
  local me = self.entity
  self.body = ent.child(me, "Body")
  self.glass = ent.find("PlayerGlass")
  if self.glass then ent.show(self.glass, false) end
  self.hasDrink, self.dancing, self.wasDancing = false, false, false
  self.t = 0
  local _, ry = ent.rot(me)
  self.yaw, self.pitch, self.face = math.rad(ry), 0.12, math.rad(ry)
  self.air = 0
  print("[player] Club Mirage: WASD + mouse; interact = dance on the floor, drink at the bar")
end

function Player:update(dt)
  local me = self.entity
  self.t = self.t + dt
  local px, py, pz = ent.pos(me)
  local lx, ly = input.look()
  self.yaw = wrap(self.yaw - lx)
  self.pitch = clamp(self.pitch + ly, -0.35, 1.05)
  local mx, my = input.move()
  local len = math.sqrt(mx * mx + my * my)
  if len > 1 then mx, my, len = mx / len, my / len, 1 end
  -- club interactions
  local onFloor = math.abs(px) < 4.4 and pz > -1.2 and pz < 5.2 and py < .5
  local atBar = px > 9.7 and pz > -2.9 and pz < 4.9
  if input.pressed("interact") then
    if onFloor then
      self.dancing = not self.dancing
      print("[player] " .. (self.dancing and "hits the dance floor" or "stops dancing"))
    elseif atBar and self.glass then
      self.hasDrink = not self.hasDrink
      ent.show(self.glass, self.hasDrink)
      if self.hasDrink then
        sound.play("club_clink", .7, 1, false)
        print("[player] bartender serves you a drink")
      end
    end
  end
  if self.dancing and len > .35 then self.dancing = false end
  local sprint = input.down("sprint") and my > .3
  local speed = sprint and SPRINT or (len < .55 and len > .01 and WALK or RUN)
  local fx, fz = math.sin(self.yaw), math.cos(self.yaw)
  local wx, wz = (fx * my - fz * mx) * speed, (fz * my + fx * mx) * speed
  if self.dancing then wx, wz = 0, 0 end
  local grounded = char.grounded(me)
  char.move(me, wx, wz, input.pressed("jump") and grounded and 6.2 or 0)
  local want = self.face
  if self.dancing then want = math.pi
  elseif len > .1 then want = math.atan(wx, wz) end
  self.face = wrap(self.face + wrap(want - self.face) * (1 - math.exp(-10 * dt)))
  ent.set_rot(me, 0, math.deg(self.face), 0)
  local vx, vy, vz = char.velocity(me)
  local s, c = math.sin(self.face), math.cos(self.face)
  self.air = grounded and 0 or self.air + dt
  anim.move(self.body, vx * s + vz * c, vz * s - vx * c, self.air < .12, vy)
  if self.dancing then
    local ph = self.t / BEAT * math.pi
    ent.set_rot(self.body, math.sin(ph) * 7, math.sin(ph * .5) * 24, math.cos(ph) * 8)
    ent.set_pos(self.body, 0, math.abs(math.sin(ph)) * .07, 0)
    self.wasDancing = true
  elseif self.wasDancing then
    ent.set_rot(self.body, 0, 0, 0)
    ent.set_pos(self.body, 0, 0, 0)
    self.wasDancing = false
  end
  px, py, pz = ent.pos(me)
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
