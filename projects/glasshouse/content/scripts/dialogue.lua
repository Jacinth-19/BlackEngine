-- dialogue.lua — node-graph dialogue runtime.
-- Graphs are *.dlg.json files authored in the editor's Dialogue window
-- (double-click a .dlg.json in Assets). Node: {speaker, text, voice,
-- emotion, next, choices=[{text,next}]}. The voice wav's amplitude
-- envelope drives the speaker's face (anim.faceAudio); without a usable
-- wav, a synthetic syllable pulse drives jaw/lips instead.
local M = {}
local EMO = { neutral = 0, warm = .25, happy = .45, sad = .7, angry = 1, fearful = .85 }

local function wrap(text, n)
  local out, line = {}, ""
  for w in (text .. " "):gmatch("(.-)%s") do
    if (#line + #w + 1 > n) and line ~= "" then out[#out + 1] = line; line = w else line = line == "" and w or line .. " " .. w end
  end
  if line ~= "" then out[#out + 1] = line end
  return table.concat(out, "\n")
end

-- dlg = D.play(speakerEnt, "dialogues/harbour_intro.dlg.json")
-- each frame: if not dlg:update(dt) then dialogue finished end
function M.play(ent, file, bySpeaker)
  local g = json.load(file)
  if not g then print("[dlg] cannot load " .. tostring(file)); return { update = function() return false end } end
  local d = { g = g, node = nil, t = 0, shown = 0, ent = ent, pick = 1, transcript = {}, map = bySpeaker }
  function d:go(id)
    local n = id and self.g.nodes[id] or nil
    self.node, self.t, self.shown, self.pick = n, 0, 0, 1
    if self.faceEnt then anim.faceStop(self.faceEnt); self.faceEnt = nil end
    if n and self.map and self.map[n.speaker] then self.faceEnt = self.map[n.speaker] elseif self.ent then self.faceEnt = self.ent end
    self.ent = self.faceEnt
    if n then
      self.transcript[#self.transcript + 1] = (n.speaker or "") .. ": " .. (n.text or "")
      if n.effects then
        -- declarative node effects: "give:item:n,quest:id,track:kind:target,flag:k=v"
        -- (inventory/quest frameworks are optional globals BI/BQ, loaded by the game)
        local fxent = _G.ent.find("Player") or self.ent  -- NB: play() parameter "ent" shadows the library here
        pcall(function()
          for item in string.gmatch(n.effects, "[^,]+") do
            local parts = {}
            for p in string.gmatch(item, "[^:]+") do parts[#parts + 1] = p end
            if parts[1] == "give" and _G.BI and fxent then _G.BI.give(fxent, parts[2], tonumber(parts[3]) or 1)
            elseif parts[1] == "quest" and _G.BQ and fxent then _G.BQ.start(fxent, parts[2])
            elseif parts[1] == "track" and _G.BQ and fxent then _G.BQ.advance(fxent, parts[2], parts[3], 1)
            elseif parts[1] == "flag" then
              local fk, fv = item:sub(6):match("^([^=]+)=(.+)$")
              if fk then save.set(fk, tonumber(fv) or fv) end
            end
          end
        end)
      end
      if self.ent then anim.face(self.ent, 0, 0, EMO[n.emotion] or 0) end
      self.voice = false
      if n.voice and n.voice ~= "" then
        sound.play(n.voice, 1, 1, false)
        if self.ent and anim.faceAudio(self.ent, n.voice) then self.voice = true end
      end
    end
  end
  function d:update(dt)
    local n = self.node
    if not n then return false end
    self.t = self.t + dt
    local text = n.text or ""
    self.shown = math.min(#text, self.shown + dt * 38)
    local full = self.shown >= #text
    if self.ent and not self.voice then
      local jaw = (not full) and (.3 + .32 * math.abs(math.sin(self.t * 11))) or 0
      anim.face(self.ent, jaw, (not full) and .3 or 0, EMO[n.emotion] or 0)
    end
    -- subtitle box (bottom centre)
    hud.rect("bc", 0, -122, 780, 104, 0.02, 0.02, 0.03, .62, 8)
    hud.text("bc", -372, -152, string.upper(n.speaker or ""), 17, 1, .82, .45, 1, 1)
    hud.text("bc", -372, -126, wrap(string.sub(text, 1, math.floor(self.shown)), 58), 20, 1, 1, 1, 1, 1)
    if n.choices and #n.choices > 0 then
      if full then
        for i, c in ipairs(n.choices) do
          local sel = i == self.pick
          hud.text("bc", -372, -72 + (i - 1) * 24, (sel and "> " or "  ") .. "[" .. i .. "] " .. c.text, 18, sel and 1 or .7, sel and .9 or .7, sel and .6 or .7, 1, 1)
        end
        if input.pressed("interact") then self.pick = self.pick % #n.choices + 1 end
        if input.pressed("fire") then self:go(n.choices[self.pick].next); return true end
      end
    elseif full then
      hud.text("bc", 340, -46, "Interact >", 16, 1, 1, 1, .65, 1)
      if input.pressed("interact") or input.pressed("fire") then
        if n.next and n.next ~= "" then self:go(n.next); return true end
        if self.faceEnt then anim.faceStop(self.faceEnt) end
        self.node = nil
        return false
      end
    end
    return true
  end
  d:go(g.start)
  return d
end

return M
