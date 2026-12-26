-- nightclub.lua — Club Mirage show director.
-- 128 BPM beat clock drives the dance-floor tiles, moving-head spots+beams,
-- strobe, confetti cannons, turntables, mirror ball and dancer routines.
local Club = {}
local BPM = 128.0
local BEAT = 60.0 / BPM
local PAL = { {1.0, .25, .65}, { .2, .85, 1.0}, { .6, .3, 1.0}, { .25, 1.0, .7} }
local CLIPS = { "dance_01", "dance_03", "dance_04" }
local TILT = 52 -- spot rig pitch (deg); beams are children aligned to the spot axis

local function tiles()
  local out = {}
  for _, id in ipairs(ent.all("Tile")) do
    local x, _, z = ent.pos(id)
    out[#out + 1] = { id = id, ix = math.floor(x + 3.5 + .5), iz = math.floor(z + .5 + .5) }
  end
  return out
end

function Club:start()
  self.t, self.beat = 0, -1
  self.started = {}
  self.tiles = tiles()
  self.rigs, self.rigLights, self.rigBeams = {}, {}, {}
  for i = 1, 4 do
    self.rigs[i] = ent.find("Rig" .. i)
    self.rigLights[i] = ent.find("Rig" .. i .. "Light")
    self.rigBeams[i] = ent.find("Rig" .. i .. "Beam")
  end
  self.strobe = ent.find("Strobe")
  self.ball = ent.find("MirrorBall")
  self.ttl, self.ttr = ent.find("TT_L"), ent.find("TT_R")
  self.dj = ent.find("DJ")
  self.heroes = { ent.find("HeroDancer1"), ent.find("HeroDancer2"), ent.find("HeroDancer3") }
  sound.music("club_techno", 1.5, .9)
  sound.play("club_crowd", .38, 1, true)
  print("[club] director live: " .. #self.tiles .. " floor tiles, 128 BPM")
end

function Club:onBeat(b)
  -- dance floor: palette wave rippling outward from the centre
  for _, tl in ipairs(self.tiles) do
    local d = math.abs(tl.ix - 3.5) + math.abs(tl.iz - 2.5)
    local k = (tl.ix + tl.iz * 2 + b) % 4 + 1
    local c = PAL[k]
    local wave = .35 + .65 * math.max(0, math.sin((b - d * .7) * 1.1))
    local bright = wave * (b % 8 == 0 and .5 or .95)
    ent.set(tl.id, "Mesh", "Emissive", c[1] * bright, c[2] * bright, c[3] * bright)
  end
  -- moving heads: color chase every 2 beats
  for i = 1, 4 do
    local c = PAL[(math.floor(b / 2) + i) % 4 + 1]
    ent.set(self.rigLights[i], "Light", "Color", c[1], c[2], c[3])
    ent.set(self.rigBeams[i], "Mesh", "Color", c[1], c[2], c[3])
  end
  -- confetti cannons every 20 beats (about every 9.4 s, synced to the loop length)
  if b % 20 == 0 and b > 0 then
    fx.burst(-5.5, 1.1, -5.2, 0, 1, 0, 120, 1, .35, .75, 4.5, 3.2, .12, 2.2, .55)
    fx.burst(5.5, 1.1, -5.2, 0, 1, 0, 120, .25, .85, 1, 4.5, 3.2, .12, 2.2, .55)
  end
  -- DJ + hero dancers cycle routines every 16 beats
  if b % 16 == 0 then
    anim.play(self.dj, CLIPS[(math.floor(b / 16)) % 3 + 1])
    for i, h in ipairs(self.heroes) do anim.play(h, CLIPS[(math.floor(b / 16) + i) % 3 + 1]) end
  end
end

function Club:update(dt)
  self.t = self.t + dt
  local bf = self.t / BEAT
  local b = math.floor(bf)
  local frac = bf - b
  if b ~= self.beat then self.beat = b; self:onBeat(b) end
  -- staggered hero starts so the three dancers are never in phase
  for i, h in ipairs(self.heroes) do
    if not self.started[i] and self.t > (i - 1) * .35 then
      self.started[i] = true
      anim.play(h, CLIPS[i])
    end
  end
  -- moving-head sweeps
  for i = 1, 4 do
    local yaw = math.sin(self.t * .55 + i * 1.7) * 42
    ent.set_rot(self.rigs[i], TILT, yaw, 0)
  end
  -- strobe: one-beat white flash every 16 beats, decaying across the beat
  if b % 16 == 8 then
    ent.set(self.strobe, "Light", "Intensity", 90 * (1 - frac))
  elseif b % 16 == 9 then
    ent.set(self.strobe, "Light", "Intensity", 0)
  end
  -- mirror ball + turntables
  ent.set_rot(self.ball, 0, (self.t * 14) % 360, 0)
  local spin = (self.t * 200) % 360
  ent.set_rot(self.ttl, 0, spin, 0)
  ent.set_rot(self.ttr, 0, (360 - spin) % 360, 0)
end

return Club
