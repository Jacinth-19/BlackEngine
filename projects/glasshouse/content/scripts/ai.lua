-- ai.lua — behaviour trees + steering behaviours for entity scripts.
--
-- Trees are Lua tables (or loaded from JSON by other tools). Node types:
--   {type="selector", name="root", children={...}}    first non-failure wins
--   {type="sequence", children={...}}                  all must succeed
--   {type="condition", fn=function(ent,bb) end}        custom predicate
--   {type="condition", key="hasTarget", value=true}    blackboard comparison
--   {type="action", name="chase", fn=function(ent,bb,dt) return "running" end}
--   {type="inverter", child={...}}
--   {type="cooldown", seconds=2, child={...}}          refires only on success
--   {type="repeat", times=3, child={...}}              until N successes
-- Leaf statuses: "success" | "failure" | "running".
-- Usage:
--   local AI = loadscript("scripts/ai.lua")()
--   AI.attach(ent, tree)          -- or AI.attach(ent, "ai/guard.bt.json")
--   AI.update(ent, dt)            -- each frame; bb._status/_leaf/_t updated
--   local bb = AI.blackboard(ent) -- read/write keys from game code
local M = {}
M.S = setmetatable({}, { __mode = "k" })

function M.blackboard(ent)
  local bb = M.S[ent]
  if not bb then bb = { _t = 0 }; M.S[ent] = bb end
  return bb
end

function M.attach(ent, tree)
  local bb = M.blackboard(ent)
  if type(tree) == "string" then
    local t = json.load(tree)
    if not t then print("[ai] cannot load tree " .. tree); return bb end
    bb._tree = t
  else
    bb._tree = tree
  end
  return bb
end

function M.detach(ent) M.S[ent] = nil end

local function tick(node, ent, bb, dt)
  local ty = node.type or "action"
  if ty == "condition" then
    local ok
    if node.fn then ok = node.fn(ent, bb) else ok = (bb[node.key] == node.value) end
    return ok and "success" or "failure"
  elseif ty == "action" then
    bb._leaf = node.name or "action"
    if node.fn then return node.fn(ent, bb, dt) or "success" end
    return "success"
  elseif ty == "selector" then
    local st = "failure"
    for _, ch in ipairs(node.children or {}) do
      st = tick(ch, ent, bb, dt)
      if st ~= "failure" then break end
    end
    return st
  elseif ty == "sequence" then
    local st = "success"
    for _, ch in ipairs(node.children or {}) do
      st = tick(ch, ent, bb, dt)
      if st ~= "success" then break end
    end
    return st
  elseif ty == "inverter" then
    local st = tick(node.child, ent, bb, dt)
    if st == "success" then return "failure"
    elseif st == "failure" then return "success" end
    return st
  elseif ty == "cooldown" then
    node._until = node._until or 0
    if bb._t < node._until then return "failure" end
    local st = tick(node.child, ent, bb, dt)
    if st == "success" then node._until = bb._t + (node.seconds or 1) end
    return st
  elseif ty == "repeat" then
    local st = tick(node.child, ent, bb, dt)
    if st == "running" then return "running" end
    if st == "failure" then node._count = 0; return "failure" end
    node._count = (node._count or 0) + 1
    local times = node.times or 0
    if times > 0 and node._count >= times then node._count = 0; return "success" end
    return "running"
  end
  return "failure"
end

function M.update(ent, dt)
  local bb = M.blackboard(ent)
  bb._t = bb._t + (dt or 0)
  if not bb._tree then return "failure" end
  local st = tick(bb._tree, ent, bb, dt or 0)
  bb._status = st
  return st
end

-- ---------------------------------------------------------------- steering
-- All steering works in the XZ plane and returns vx, vz (plus distance for seek).
local function px(o) return o.x or o[1] end
local function pz(o) return o.z or o[2] end

-- Move toward a target, slowing inside arriveRadius. Returns vx, vz, dist.
function M.seek(x, z, tx, tz, maxSpeed, arriveR)
  local dx, dz = tx - x, tz - z
  local d = math.sqrt(dx * dx + dz * dz)
  if d < 1e-6 then return 0, 0, 0 end
  local sp = maxSpeed or 1
  if arriveR and arriveR > 0 and d < arriveR then sp = sp * (d / arriveR) end
  return dx / d * sp, dz / d * sp, d
end

-- Move away from a threat at full speed.
function M.flee(x, z, tx, tz, maxSpeed)
  local vx, vz = M.seek(x, z, tx, tz, maxSpeed or 1)
  return -vx, -vz
end

-- Repulsion from neighbours closer than radius. `others` holds {x=,z=} or {x,z}.
function M.separation(x, z, others, radius, maxSpeed)
  local vx, vz = 0, 0
  for _, o in ipairs(others or {}) do
    local dx, dz = x - px(o), z - pz(o)
    local d2 = dx * dx + dz * dz
    if d2 > 1e-6 and d2 < radius * radius then
      local d = math.sqrt(d2)
      local w = (1 - d / radius) * (maxSpeed or 1)
      vx = vx + dx / d * w
      vz = vz + dz / d * w
    end
  end
  return vx, vz
end

function M.wander(angle, speed)
  return math.cos(angle) * (speed or 1), math.sin(angle) * (speed or 1)
end

-- Weighted sum of {vx=,vz=,w=} (or {vx,vz,w}) steering vectors, optionally
-- clamped to maxSpeed magnitude.
function M.combine(list, maxSpeed)
  local vx, vz = 0, 0
  for _, s in ipairs(list or {}) do
    local w = s.w or s[3] or 1
    vx = vx + (s.vx or s[1]) * w
    vz = vz + (s.vz or s[2]) * w
  end
  if maxSpeed then
    local m = math.sqrt(vx * vx + vz * vz)
    if m > maxSpeed and m > 1e-6 then vx, vz = vx / m * maxSpeed, vz / m * maxSpeed end
  end
  return vx, vz
end

return M
