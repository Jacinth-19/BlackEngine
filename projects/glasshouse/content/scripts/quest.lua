-- quest.lua — ordered objective quests defined in quests.json:
--   {"harbour_errands": {"name": "...", "desc": "...", "steps": [
--      {"type":"talk",    "target":"Mira",       "text":"Talk to Mira"},
--      {"type":"collect", "target":"brass_key", "count":2, "text":"..."},
--      {"type":"reach",   "target":"GuardPost", "text":"..."},
--      {"type":"defeat",  "target":"rat",       "count":3, "text":"..."}]}}
-- Game code reports world events with Quest.advance(ent, kind, target, n).
-- Dialogue graphs can do it declaratively via node effects, e.g.
--   effects = "quest:harbour_errands,track:talk:Mira"
-- Usage:
--   local Q = loadscript("scripts/quest.lua")()
--   Q.load("quests.json"); Q.bindInventory(Inv)   -- collect steps auto-advance
--   Q.start(playerEnt, "harbour_errands")
--   hud.text("tl", 14, 64, Q.objectiveText(playerEnt) or "", ...)
local M = { defs = {}, onComplete = nil }
M.state = setmetatable({}, { __mode = "k" })

function M.load(file)
  local d = json.load(file or "quests.json")
  if d then M.defs = d end
  return M.defs
end

local function st(ent)
  local s = M.state[ent]
  if not s then s = { active = {} }; M.state[ent] = s end
  return s
end

function M.start(ent, id)
  local def = M.defs[id]
  if not def then print("[quest] unknown quest " .. tostring(id)); return false end
  st(ent).active[id] = { step = 1, progress = 0, done = false }
  print("[quest] started: " .. (def.name or id))
  return true
end

function M.isDone(ent, id)
  local qs = st(ent).active[id]
  return qs ~= nil and qs.done or false
end

-- Advance matching collect/talk/reach/defeat steps. Returns true when a step
-- completed (possibly finishing the quest).
function M.advance(ent, kind, target, n)
  n = n or 1
  local completed = false
  for id, qs in pairs(st(ent).active) do
    if not qs.done then
      local def = M.defs[id]
      local step = def and def.steps and def.steps[qs.step]
      if step and step.type == kind and (step.target == nil or step.target == target) then
        qs.progress = qs.progress + n
        if qs.progress >= (step.count or 1) then
          qs.progress = 0
          qs.step = qs.step + 1
          completed = true
          if qs.step > #def.steps then
            qs.done = true
            print("[quest] complete: " .. (def.name or id))
            if M.onComplete then M.onComplete(ent, id) end
          else
            print("[quest] " .. (def.name or id) .. " -> " .. (def.steps[qs.step].text or ""))
          end
        end
      end
    end
  end
  return completed
end

-- First unfinished quest's current step: id, stepDef, progress | nil
function M.current(ent)
  for id, qs in pairs(st(ent).active) do
    if not qs.done then
      local def = M.defs[id]
      return id, def.steps[qs.step], qs.progress
    end
  end
  return nil
end

function M.objectiveText(ent)
  local id, step, prog = M.current(ent)
  if not id then return nil end
  local text = step.text or (M.defs[id].name or id)
  if step.count and step.count > 1 then
    text = text .. " (" .. tostring(prog) .. "/" .. tostring(step.count) .. ")"
  end
  return text
end

-- Wire inventory pickups into collect steps.
function M.bindInventory(Inv)
  Inv.hook = function(ent, action, id, n)
    if action == "give" then M.advance(ent, "collect", id, n) end
  end
end

return M
