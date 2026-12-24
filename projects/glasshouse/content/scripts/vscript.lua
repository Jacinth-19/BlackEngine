-- vscript.lua — JSON node-graph visual scripts with a cooperative debugger.
-- Graph format: {"start": "n1", "nodes": {"n1": {"type": "print", "text": "...", "next": "n2"}}}
-- Node types:
--   print {text}                    set   {var, value}        inc {var, by}
--   if    {var, cmp, value, then, else}
--   goto  {next}                    wait  {time, next}
--   emit  {event, a, b, c}          move  {ent, x, y, z, next}
--   end
-- Values may be numbers or "$var" back-references. Every node except
-- goto/if/wait/end falls through to its "next" field.
--
-- Debugging (editor Visual Script Debugger window, or from Lua):
--   vsdbg.setBreak("n3", true); vsdbg.breakMode(true)   -- pause at n3
--   vsdbg.step()                                        -- run one node, pause
--   vsdbg.breakMode(false)                              -- continue freely
--   vsdbg.trace()                                       -- log lines (also in editor)
-- Usage: local vs = loadscript("scripts/vscript.lua")().play("scripts/foo.vs.json", {trace=true})
--        vs:update(dt) each frame; vs.vars / vs.done inspectable.
local M = { onEmit = nil }

local function val(v, vars)
  if type(v) == "string" and v:sub(1, 1) == "$" then return vars[v:sub(2)] or 0 end
  return v
end

function M.play(file, opts)
  opts = opts or {}
  local g = json.load(file)
  if not g or not g.nodes then
    print("[vs] cannot load " .. tostring(file))
    return { vars = {}, done = true, update = function() return false end }
  end
  local inst = { vars = {}, done = false, node = g.start, wt = 0, waiting = false }
  local co = coroutine.create(function()
    local guard = 0
    while inst.node do
      local id = inst.node
      local n = g.nodes[id]
      if not n then print("[vs] missing node " .. tostring(id)); break end
      if opts.trace or vsdbg.breakMode() then vsdbg.log("[vs] at " .. id .. " (" .. tostring(n.type) .. ")") end
      while vsdbg.decide(id) == 1 do coroutine.yield() end
      if opts.trace then vsdbg.log("[vs] run " .. id) end
      local ty = n.type or "print"
      if ty == "end" then
        break
      elseif ty == "print" then
        print("[vs] " .. tostring(n.text or ""))
      elseif ty == "set" then
        inst.vars[n.var] = val(n.value, inst.vars)
      elseif ty == "inc" then
        inst.vars[n.var] = (inst.vars[n.var] or 0) + (val(n.by, inst.vars) or 1)
      elseif ty == "move" then
        local e = ent.find(n.ent)
        if e then ent.set_pos(e, n.x or 0, n.y or 0, n.z or 0) end
      elseif ty == "emit" then
        if net then net.send(n.event, n.a or 0, n.b or 0, n.c or 0) end
        if M.onEmit then M.onEmit(n.event, n.a, n.b, n.c) end
      elseif ty == "wait" then
        inst.node = n.next
        coroutine.yield("wait", n.time or 0)
      elseif ty == "goto" then
        inst.node = n.next
      elseif ty == "if" then
        local v = inst.vars[n.var] or 0
        local t2 = val(n.value, inst.vars) or 0
        local cmp = n.cmp or ">="
        local r = false
        if cmp == ">=" then r = v >= t2
        elseif cmp == "<=" then r = v <= t2
        elseif cmp == "==" then r = v == t2
        elseif cmp == "~=" then r = v ~= t2
        elseif cmp == ">" then r = v > t2
        else r = v < t2 end
        inst.node = r and n["then"] or n["else"]
      else
        print("[vs] unknown node type " .. tostring(ty))
      end
      guard = guard + 1
      if guard > 100000 then print("[vs] loop guard tripped"); break end
      if ty ~= "goto" and ty ~= "if" and ty ~= "wait" and ty ~= "end" then
        inst.node = n.next
      end
    end
    inst.done = true
  end)
  function inst:update(dt)
    if inst.done then return false end
    if inst.waiting then
      inst.wt = inst.wt - dt
      if inst.wt > 0 then return true end
      inst.waiting = false
    end
    local ok, tag, secs = coroutine.resume(co)
    if not ok then
      print("[vs] error: " .. tostring(tag))
      inst.done = true
      return false
    end
    if tag == "wait" then inst.waiting = true; inst.wt = secs or 0 end
    return not inst.done
  end
  return inst
end

return M
