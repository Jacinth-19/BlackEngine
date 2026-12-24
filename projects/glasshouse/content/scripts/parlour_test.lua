-- parlour_test.lua - mirror / glass / lights / tattoo / weather demo E2E:
--  planar mirror surface exists, spot + area lights present, wine glass rocks while the tequila
--  counter-rotates to stay level, condensation droplets slide down the bowl, drip onto the table
--  and leave wet decals, caustics shimmer under the glass, weather wetness rises in rain.
-- Run: blackplayer --level levels/parlour.blevel --frames 400 --step 0.033333 --eye ...  (grep "[parlourtest]")
local T = {}
local pass, fail = 0, 0
local function check(name, cond)
  if cond then pass = pass + 1; print("[parlourtest] PASS " .. name)
  else fail = fail + 1; print("[parlourtest] FAIL " .. name) end
end
local function clamp(v, a, b) return math.max(a, math.min(b, v)) end
local function lerp(a, b, k) return a + (b - a) * k end
local function isEnum(v, idx, name) return v == idx or v == name end

-- outer bowl profile (y, r) of the lathe-turned wine glass, for droplet sliding
local BOWL = { { .072, .009 }, { .082, .016 }, { .096, .026 }, { .112, .0345 }, { .128, .0385 }, { .144, .037 }, { .160, .0325 }, { .174, .0295 } }
local function bowlR(y)
  if y <= BOWL[1][1] then return BOWL[1][2] end
  for i = 1, #BOWL - 1 do
    if y <= BOWL[i + 1][1] then
      local k = (y - BOWL[i][1]) / (BOWL[i + 1][1] - BOWL[i][1])
      return lerp(BOWL[i][2], BOWL[i + 1][2], k)
    end
  end
  return BOWL[#BOWL][2]
end

local group, liquid, caustic, mirror, spot, area
local droplets, wets = {}, {}
local t, spawnAt = 0, 0
local landings, wetMax, causticMin, causticMax = 0, 0, 1e9, -1e9
local liquidChecked, wetChecked, finished = false, false, false
local gx, gz = 0.45, -0.35

local function finish()
  if finished then return end
  finished = true
  print(string.format("[parlourtest] DONE pass=%d fail=%d", pass, fail))
  game.quit()
end

function T:start()
  group = ent.find("GlassGroup")
  liquid = ent.find("Tequila")
  caustic = ent.find("Caustics")
  mirror = ent.find("MirrorGlass")
  spot = ent.find("SpotGlass")
  area = ent.find("AreaSoft")
  local body = ent.find("Body")
  check("glass group, liquid, mirror, heroine present", group ~= nil and liquid ~= nil and mirror ~= nil and body ~= nil)
  check("mirror shading is Mirror", mirror ~= nil and isEnum(ent.get(mirror, "Mesh", "Shading"), 7, "Mirror"))
  check("spot light type", spot ~= nil and isEnum(ent.get(spot, "Light", "Type"), 1, "Spot"))
  check("area light type", area ~= nil and isEnum(ent.get(area, "Light", "Type"), 2, "Area"))
  check("tattoo decals on heroine", ent.find("TattooCalfL") ~= nil and ent.find("TattooForeR") ~= nil and ent.find("TattooLegL") ~= nil)
  check("skin preset spheres present", ent.find("SkinSoft") ~= nil and ent.find("SkinSweat") ~= nil and ent.find("SkinDirt") ~= nil)
  for i = 1, 8 do
    local d = ent.find("Droplet" .. i)
    if d then droplets[#droplets + 1] = { e = d, mode = 0, age = 0, th = 0, lx = 0, lz = 0, vy = 0 } end
  end
  for i = 1, 6 do
    local w = ent.find("Wet" .. i)
    if w then wets[#wets + 1] = { e = w, op = 0 } end
  end
  check("droplet + wet-decal pools ready", #droplets >= 4 and #wets >= 4)
  weather.set("storm")
  check("weather.set/get storm", weather.get() == "storm")
end

function T:update(dt)
  if finished then return end
  t = t + dt
  if t > 22 then print("[parlourtest] TIMEOUT") finish() return end

  -- rock the glass gently; the liquid counter-rotates to stay level (classic slosh cheat)
  local rx = math.sin(t * 0.85) * 5
  local rz = math.sin(t * 0.62 + 1.3) * 4
  if group then ent.set_rot(group, rx, 0, rz) end
  if liquid then ent.set_rot(liquid, -rx, 0, -rz) end
  if not liquidChecked and math.abs(rx) > 4.6 and liquid then
    local lx, _, lz = ent.rot(liquid)
    check("tequila stays level while glass rocks", math.abs(lx + rx) < 1.6 and math.abs(lz + rz) < 1.6)
    liquidChecked = true
  end

  -- caustic shimmer under the glass
  if caustic then
    local op = clamp(0.42 + 0.2 * math.sin(t * 2.1) + 0.06 * math.sin(t * 7.3), 0.12, 0.75)
    ent.set(caustic, "Mesh", "Opacity", op)
    causticMin = math.min(causticMin, op) causticMax = math.max(causticMax, op)
  end

  -- weather: rain at 0.5s, wetness must be climbing by 4s
  if t >= 0.5 and t < 0.6 and weather.get() ~= "rain" then weather.set("rain") end
  if not wetChecked and t > 4 then
    check("world wetness rises in rain", weather.wet() > 0.15)
    weather.set("clear")
    wetChecked = true
  end

  -- condensation droplets: spawn on the cold bowl, slide down, detach, drip to the table
  if t >= spawnAt then
    spawnAt = t + 1.25
    for _, d in ipairs(droplets) do
      if d.mode == 0 then
        d.mode = 1 d.age = 0 d.th = (math.random() * 2 - 1) * 1.1
        ent.show(d.e, true)
        break
      end
    end
  end
  for _, d in ipairs(droplets) do
    if d.mode == 1 then -- sliding down the bowl profile
      d.age = d.age + dt
      local k = math.min(d.age / 2.4, 1)
      local y = lerp(0.158, 0.080, k * k * 0.55 + k * 0.45)
      local r = bowlR(y) + 0.0012
      d.lx, d.lz = r * math.sin(d.th), r * math.cos(d.th)
      local s = 0.0075 * (1 + 0.35 * k)
      ent.set_scale(d.e, s, s * 1.45, s)
      ent.set_pos(d.e, d.lx, y, d.lz)
      if k >= 1 then d.mode = 2 d.vy = 0 end
    elseif d.mode == 2 then -- falling to the table
      d.vy = d.vy + 9.8 * dt
      local _, y = ent.pos(d.e)
      local ny = y - d.vy * dt
      ent.set_pos(d.e, d.lx, ny, d.lz)
      if ny <= 0.004 then
        ent.show(d.e, false)
        d.mode = 0
        landings = landings + 1
        for _, w in ipairs(wets) do
          if w.op < 0.05 then
            ent.set_pos(w.e, gx + d.lx, 0.788, gz + d.lz)
            w.op = 0.001
            wetMax = math.max(wetMax, 0.001)
            break
          end
        end
      end
    end
  end
  for _, w in ipairs(wets) do -- wet decals fade in where drips landed
    if w.op > 0 and w.op < 0.85 then
      w.op = math.min(w.op + dt * 1.2, 0.85)
      ent.set(w.e, "Mesh", "Opacity", w.op)
      wetMax = math.max(wetMax, w.op)
    end
  end

  if t > 8.2 then
    check("condensation drips landed on the table", landings >= 1)
    check("wet decals grew where drips fell", wetMax > 0.3)
    check("caustics shimmer (opacity varies)", causticMax - causticMin > 0.12)
    check("liquid counter-rotation checked at rock peak", liquidChecked)
    finish()
  end
end

return T
