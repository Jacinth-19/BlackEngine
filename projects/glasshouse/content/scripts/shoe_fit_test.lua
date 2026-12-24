-- shoe_fit_test.lua - Sakura Rabbit-style demos, applied to Black Engine:
--  1) automatic shoe fitting (the linked video): the foot finds a nearby shoe and slips in
--  2) shader-graph dissolve (Mesh.Dissolve + baked noise)
--  3) interactive stocking-knit cloth: grab, stretch under tension, tear a run, repair
--  4) cloth liquids: droplets spawned on the knit slide downhill, shed trails, drip,
--     and are flung free when the knit is strained past the liquid's hold
--  5) cloth wrap: knit pulled around a pole obstacle (UocmrQpvmK8) stays wrapped under tension
-- Run: blackplayer --level levels/shoe_test.blevel  (grep "[shoetest]")
local T = {}
local pass, fail = 0, 0
local function check(name, cond)
  if cond then pass = pass + 1; print("[shoetest] PASS " .. name)
  else fail = fail + 1; print("[shoetest] FAIL " .. name) end
end
local function dist3(ax, ay, az, bx, by, bz) local dx, dy, dz = ax - bx, ay - by, az - bz return math.sqrt(dx * dx + dy * dy + dz * dz) end
local function lerp(a, b, k) return a + (b - a) * k end
local function smooth(k) return k * k * (3 - 2 * k) end
local function lerpAngle(a, b, k)
  local d = (b - a) % 360 if d > 180 then d = d - 360 elseif d < -180 then d = d + 360 end
  return a + d * k
end

local body, shoe, sheet, block
local stage, t, totalT = 0, 0, 0
local idleFoot, shoeHome, shoeYaw0, abovePt, grabPt0, grabPtW
local maxDev = 0
local liqY0, liqMinY, maxFall = -1, 1e9, 0

local function footSocket()
  local x, y, z, fx, fy, fz = ent.socket(body, "RightFoot")
  return x, y, z, fx, fy, fz
end
local function shoeFwd(yawDeg)
  local r = math.rad(yawDeg)
  return math.sin(r), math.cos(r)
end
local function expectedShoePos()
  local x, y, z, fx, _, fz = footSocket()
  local l = math.sqrt(fx * fx + fz * fz + 1e-9)
  fx, fz = fx / l, fz / l
  return x + fx * 0.04, y - 0.085, z + fz * 0.04, math.deg(math.atan(fx, fz))
end
local function placeShoeOnFoot()
  local sx, sy, sz, yaw = expectedShoePos()
  ent.set_pos(shoe, sx, sy, sz)
  ent.set_rot(shoe, 0, yaw, 0)
end
local function finish()
  print(string.format("[shoetest] DONE pass=%d fail=%d", pass, fail))
  game.quit()
end

function T:start()
  body = ent.find("Body")
  shoe = ent.find("ShoeR")
  sheet = ent.find("ClothSheet")
  block = ent.find("DissolveBlock")
  check("body, shoe, cloth sheet, dissolve block present", body ~= nil and shoe ~= nil and sheet ~= nil and block ~= nil)
  if not (body and shoe and sheet and block) then finish() return end
  idleFoot = { footSocket() }
  -- place the shoe within real leg reach of the standing foot (a walking character would step to it:
  -- the foot seeks along the leg's reach sphere). Offset 0.14 m to the side, 0.16 m ahead of the foot home.
  local _, _, _, ffx, _, ffz = footSocket()
  local fl = math.sqrt(ffx * ffx + ffz * ffz + 1e-9) ffx, ffz = ffx / fl, ffz / fl
  local rx, rz = ffz, -ffx
  ent.set_pos(shoe, idleFoot[1] + rx * 0.14 + ffx * 0.16, 0, idleFoot[3] + rz * 0.14 + ffz * 0.16)
  shoeYaw0 = math.deg(math.atan(ffx, ffz))
  ent.set_rot(shoe, 0, shoeYaw0, 0)
  shoeHome = { ent.pos(shoe) }
  local sfx, sfz = shoeFwd(shoeYaw0)
  abovePt = { shoeHome[1] - sfx * 0.10, shoeHome[2] + 0.24, shoeHome[3] - sfz * 0.10 }
  check("dissolve starts at 0", (ent.get(block, "Mesh", "Dissolve") or 0) < 0.001)
  check("gfx.glitch round-trip", math.abs((gfx.glitch(0.7) or 0) - 0.7) < 0.001 and math.abs(gfx.glitch() - 0.7) < 0.001)
  gfx.glitch(0)
  stage = 1
end

function T:update(dt)
  if stage == 0 then return end
  t = t + dt totalT = totalT + dt
  if totalT > 25 then print("[shoetest] TIMEOUT") finish() return end

  if stage == 1 then -- seek: foot lifts and travels to hover over the shoe
    local k = math.min(t / 1.4, 1)
    local e = smooth(k)
    local tx, ty, tz = lerp(idleFoot[1], abovePt[1], e), lerp(idleFoot[2], abovePt[2], e) + math.sin(k * math.pi) * 0.10, lerp(idleFoot[3], abovePt[3], e)
    anim.ikFoot(body, "R", tx, ty, tz, math.sin(math.min(k * 1.4, 1) * math.pi * 0.5))
    local fx, fy, fz = footSocket()
    maxDev = math.max(maxDev, dist3(fx, fy, fz, idleFoot[1], idleFoot[2], idleFoot[3]))
    if k >= 1 then
      check("foot sought the nearby shoe", maxDev > 0.15)
      stage, t = 2, 0
    end
  elseif stage == 2 then -- insert: slide down into the shoe; shoe turns to meet the foot
    local k = math.min(t / 1.2, 1)
    local e = smooth(k)
    local _, _, _, fx2, _, fz2 = footSocket()
    local fl = math.sqrt(fx2 * fx2 + fz2 * fz2 + 1e-9) fx2, fz2 = fx2 / fl, fz2 / fl
    local sx, sy, sz = ent.pos(shoe)
    local ax, ay, az = sx - fx2 * 0.05, sy + 0.085, sz - fz2 * 0.05
    anim.ikFoot(body, "R", lerp(abovePt[1], ax, e), lerp(abovePt[2], ay, e), lerp(abovePt[3], az, e), 1)
    local footYaw = math.deg(math.atan(fx2, fz2))
    ent.set_rot(shoe, 0, lerpAngle(shoeYaw0, footYaw, e), 0)
    if k >= 1 then
      local px, py, pz = footSocket()
      check("foot inserted into the shoe", dist3(px, py, pz, ax, ay, az) < 0.10)
      stage, t = 3, 0
    end
  elseif stage == 3 then -- equip: shoe follows the foot socket; IK weight releases
    local k = math.min(t / 0.8, 1)
    placeShoeOnFoot()
    local px, py, pz = footSocket()
    anim.ikFoot(body, "R", px, py, pz, 1 - k)
    if k >= 1 then
      local ex, ey, ez = expectedShoePos()
      local sx, sy, sz = ent.pos(shoe)
      check("shoe equipped and follows the foot", dist3(sx, sy, sz, ex, ey, ez) < 0.06)
      stage, t = 4, 0
    end
  elseif stage == 4 then -- dissolve the block (shader-graph noise)
    ent.set(block, "Mesh", "Dissolve", 0.55)
    check("dissolve amount set on mesh", math.abs((ent.get(block, "Mesh", "Dissolve") or 0) - 0.55) < 0.001)
    stage, t = 5, 0
  elseif stage == 5 then -- grab the knit sheet and pull
    local sx, sy, sz = ent.pos(sheet)
    grabPt0 = { sx, sy - 0.85, sz }
    cloth.grab(sheet, grabPt0[1], grabPt0[2], grabPt0[3])
    stage, t = 6, 0
  elseif stage == 6 then
    local k = math.min(t / 1.2, 1)
    local e = smooth(k)
    cloth.drag(sheet, grabPt0[1], grabPt0[2] - 0.55 * e, grabPt0[3] + 0.35 * e)
    if k >= 1 then
      local st, tr = cloth.strain(sheet)
      print(string.format("[shoetest] diag strain=%.2f tears=%d grabPt0=%.2f,%.2f,%.2f sheetPos=%s", st, tr, grabPt0[1], grabPt0[2], grabPt0[3], tostring(ent.pos(sheet))))
      check("grabbed knit stretches under tension", st > 3)
      stage, t = 7, 0
    end
  elseif stage == 7 then -- pull past the tear threshold: the knit runs
    local k = math.min(t / 1.4, 1)
    local e = smooth(k)
    cloth.drag(sheet, grabPt0[1], grabPt0[2] - 0.55 - 0.62 * e, grabPt0[3] + 0.35 + 0.45 * e) -- total ~1.17 m down, 0.8 m toward camera: tears while still hanging, never through the floor
    if k >= 1 then
      local st2, tears = cloth.strain(sheet)
      print(string.format("[shoetest] diag2 strain=%.2f tears=%d", st2, tears))
      check("knit tears into a run under overload", tears > 0)
      cloth.letgo(sheet)
      cloth.reset(sheet)
      stage, t = 8, 0
    end
  elseif stage == 8 then -- wrap: after tear/reset the sheet hangs behind WrapPole; grab its bottom-left corner
    placeShoeOnFoot()
    if t > 0.5 then
      local sx, sy, sz = ent.pos(sheet)
      grabPtW = { sx - 0.55, sy - 1.62, sz }
      cloth.grab(sheet, grabPtW[1], grabPtW[2], grabPtW[3])
      stage, t = 9, 0
    end
  elseif stage == 9 then -- pull the corner east and toward the camera, around the pole (straps tension on the obstacle)
    placeShoeOnFoot()
    local k = math.min(t / 1.4, 1)
    local e = smooth(k)
    cloth.drag(sheet, grabPtW[1] + 0.85 * e, grabPtW[2] - 0.18 * e, grabPtW[3] + 0.55 * e)
    if k >= 1 then
      local stw = cloth.strain(sheet)
      local pw = math.min(cloth.near(sheet, 1.64, 1.0, -0.30), cloth.near(sheet, 1.64, 1.15, -0.30), cloth.near(sheet, 1.64, 1.3, -0.30))
      local pe = math.min(cloth.near(sheet, 1.76, 1.0, -0.30), cloth.near(sheet, 1.76, 1.15, -0.30), cloth.near(sheet, 1.76, 1.3, -0.30))
      local pf = math.min(cloth.near(sheet, 1.7, 1.0, -0.24), cloth.near(sheet, 1.7, 1.15, -0.24), cloth.near(sheet, 1.7, 1.3, -0.24))
      print(string.format("[shoetest] diag wrap strain=%.2f nearW=%.3f nearE=%.3f nearF=%.3f", stw, pw, pe, pf))
      check("knit wraps the pole under pull", pw < 0.06 and pe < 0.06 and pf < 0.06)
      check("wrapped knit is under tension", stw > 4)
      cloth.letgo(sheet)
      cloth.reset(sheet)
      -- wet the knit: droplets on the top band of the repaired sheet
      cloth.wipe(sheet)
      cloth.drop(sheet, "water", 8)
      cloth.drop(sheet, "blood", 4)
      local n0 = cloth.drops(sheet)
      liqY0 = cloth.dropY(sheet)
      liqMinY = liqY0
      print(string.format("[shoetest] diag droplets spawned=%d y0=%.2f", n0, liqY0))
      check("droplets spawned on knit", n0 >= 12)
      check("droplets start high on sheet", liqY0 > 1.8)
      stage, t = 10, 0
    end
  elseif stage == 10 then -- let the droplets run downhill along the hanging knit (trails, merges, hem drips)
    placeShoeOnFoot()
    local y = cloth.dropY(sheet)
    if y > 0 then liqMinY = math.min(liqMinY, y) end
    if t > 1.8 then
      print(string.format("[shoetest] diag droplets after slide n=%d minY=%.2f falling=%d", cloth.drops(sheet), liqMinY, cloth.falling(sheet)))
      check("droplets slide downhill on cloth", liqMinY > 0 and liqMinY < liqY0 - 0.25)
      check("droplets persist while sliding", cloth.drops(sheet) > 0)
      -- wipe clean, grab the knit again and wet the grab point itself
      cloth.wipe(sheet)
      check("wipe clears droplets", cloth.drops(sheet) == 0)
      local sx, sy, sz = ent.pos(sheet)
      grabPt0 = { sx, sy - 0.85, sz }
      cloth.grab(sheet, grabPt0[1], grabPt0[2], grabPt0[3])
      cloth.drop(sheet, "water", 8)
      check("droplets spawn at grab point", cloth.drops(sheet) >= 8)
      maxFall = 0
      stage, t = 11, 0
    end
  elseif stage == 11 then -- haul the wetted knit hard: local strain should fling droplets free
    placeShoeOnFoot()
    local k = math.min(t / 1.4, 1)
    local e = smooth(k)
    cloth.drag(sheet, grabPt0[1], grabPt0[2] - 1.30 * e, grabPt0[3] + 0.95 * e)
    maxFall = math.max(maxFall, cloth.falling(sheet))
    if k >= 1 then
      local st3, tr3 = cloth.strain(sheet)
      print(string.format("[shoetest] diag fling strain=%.2f tears=%d maxFalling=%d drops=%d", st3, tr3, maxFall, cloth.drops(sheet)))
      check("strained knit flings droplets free", maxFall > 0)
      cloth.letgo(sheet)
      cloth.reset(sheet)
      stage, t = 12, 0
    end
  elseif stage == 12 then -- settle: shoe still worn, dissolve block dissolving (keep it placed every frame: world pos refreshes on update)
    placeShoeOnFoot()
    if t > 0.6 then
      local ex, ey, ez = expectedShoePos()
      local sx, sy, sz = ent.pos(shoe)
      check("shoe stays on after the cloth demo", dist3(sx, sy, sz, ex, ey, ez) < 0.07)
      stage = 0
      finish()
    end
  end
end

return T
