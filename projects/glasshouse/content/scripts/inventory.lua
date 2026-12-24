-- inventory.lua — per-entity inventories over an items.json database.
-- Database format: {"brass_key": {"name": "Brass key", "weight": 0.2,
--                                  "stack": 5, "desc": "..."}}
-- Usage:
--   local Inv = loadscript("scripts/inventory.lua")()
--   Inv.loadDB("items.json")
--   Inv.give(playerEnt, "brass_key", 1)
--   if Inv.has(playerEnt, "brass_key") then ... end
--   Inv.save(playerEnt) / Inv.load(playerEnt)   (session save via save.*)
-- Set Inv.hook = function(ent, action, id, n) end to observe changes
-- (quest.lua does this automatically via Quest.bindInventory(Inv)).
local M = { db = {}, hook = nil }
M.inv = setmetatable({}, { __mode = "k" })

function M.loadDB(file)
  local d = json.load(file or "items.json")
  if d then M.db = d end
  return M.db
end

local function bag(ent)
  local b = M.inv[ent]
  if not b then b = { items = {} }; M.inv[ent] = b end
  return b
end

function M.give(ent, id, n)
  n = n or 1
  local b = bag(ent)
  b.items[id] = (b.items[id] or 0) + n
  if M.hook then M.hook(ent, "give", id, n) end
  return b.items[id]
end

function M.take(ent, id, n)
  n = n or 1
  local b = bag(ent)
  local have = b.items[id] or 0
  local took = math.min(have, n)
  if took > 0 then
    b.items[id] = have - took
    if b.items[id] <= 0 then b.items[id] = nil end
    if M.hook then M.hook(ent, "take", id, took) end
  end
  return took
end

function M.count(ent, id) return bag(ent).items[id] or 0 end

function M.has(ent, id, n) return M.count(ent, id) >= (n or 1) end

function M.name(id)
  local d = M.db[id]
  return d and d.name or id
end

function M.weight(ent)
  local total = 0
  for id, n in pairs(bag(ent).items) do
    local d = M.db[id]
    total = total + (d and (d.weight or 0) or 0) * n
  end
  return total
end

-- Sorted array of {id=, n=, name=, weight=}
function M.list(ent)
  local out = {}
  for id, n in pairs(bag(ent).items) do
    local d = M.db[id] or {}
    out[#out + 1] = { id = id, n = n, name = d.name or id, weight = d.weight or 0 }
  end
  table.sort(out, function(a, b) return a.id < b.id end)
  return out
end

function M.clear(ent) bag(ent).items = {} end

function M.save(ent) save.set("inv_" .. tostring(ent), bag(ent).items) end

function M.load(ent)
  local t = save.get("inv_" .. tostring(ent))
  if type(t) == "table" then bag(ent).items = t end
end

return M
