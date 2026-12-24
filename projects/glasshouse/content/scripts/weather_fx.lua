-- weather_fx.lua - harbour weather dressing: reflective puddles that fill as the world gets wet,
-- rain splash rings around the player, and weather/time keys (1 clear, 2 cloud, 3 rain, 4 storm,
-- 5 snow, T advance time of day +3h). Env overrides for captures: BLACK_WEATHER=rain BLACK_HOUR=21.5
local T = {}
local player = nil
local puddles, rings = {}, {}
local ringState = {}
local spawnAcc = 0

local function keyPressed(k)
  local ok, v = pcall(function() return input.pressed(k) end)
  return ok and v
end
local function rnd(a, b) return a + math.random() * (b - a) end

function T:start()
  player = ent.find("Player")
  for i = 1, 12 do
    local p = ent.find("Puddle" .. i)
    if p then puddles[#puddles + 1] = p end
  end
  for i = 1, 18 do
    local r = ent.find("Ring" .. i)
    if r then
      rings[#rings + 1] = r
      ringState[r] = { age = 9 }
    end
  end
  if os and os.getenv then
    local w = os.getenv("BLACK_WEATHER")
    if w and w ~= "" then weather.set(w) print("[weather] start weather=" .. w) end
    local h = os.getenv("BLACK_HOUR")
    if h then weather.hour(tonumber(h)) print("[weather] start hour=" .. h) end
  end
end

function T:update(dt)
  -- weather + time keys (action names if mapped, raw keys otherwise; harmless if neither)
  if keyPressed("1") then weather.set("clear") print("[weather] clear") end
  if keyPressed("2") then weather.set("cloud") print("[weather] cloud") end
  if keyPressed("3") then weather.set("rain") print("[weather] rain") end
  if keyPressed("4") then weather.set("storm") print("[weather] storm") end
  if keyPressed("5") then weather.set("snow") print("[weather] snow") end
  if keyPressed("t") or keyPressed("T") then weather.hour(weather.time() + 3) print("[weather] hour=" .. tostring(weather.time())) end

  -- puddles mirror the sky more strongly as the world wets (and slowly dry out after)
  local want = weather.wet() * 0.92
  for _, p in ipairs(puddles) do
    local cur = ent.get(p, "Mesh", "Opacity") or 0
    if math.abs(cur - want) > 0.02 then ent.set(p, "Mesh", "Opacity", want) end
  end

  -- splash rings where the rain lands (around the player)
  local raining = weather.get() == "rain" or weather.get() == "storm"
  if raining and player then
    spawnAcc = spawnAcc + dt * (weather.get() == "storm" and 6 or 3)
    while spawnAcc >= 1 do
      spawnAcc = spawnAcc - 1
      for _, r in ipairs(rings) do
        if ringState[r].age >= 0.55 then
          local px, _, pz = ent.pos(player)
          local a, rr = math.random() * 6.283, rnd(1.2, 7)
          ent.set_pos(r, px + math.cos(a) * rr, 0.03, pz + math.sin(a) * rr)
          ringState[r].age = 0
          break
        end
      end
    end
  end
  for _, r in ipairs(rings) do
    local st = ringState[r]
    if st.age < 0.55 then
      st.age = st.age + dt
      local k = math.min(st.age / 0.55, 1)
      local s = 0.12 + k * 0.5
      ent.set_scale(r, s, 1, s)
      ent.set(r, "Mesh", "Opacity", 0.75 * (1 - k))
      if k >= 1 then ent.set(r, "Mesh", "Opacity", 0) end
    end
  end
end

return T
