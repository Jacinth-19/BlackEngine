-- systems_test.lua — headless self-test for the systems pack:
-- spline, world streaming, inventory, quests, dialogue effects, behaviour
-- trees + steering, visual-script debugger, localization, analytics,
-- texture streaming knobs, facial emotion presets, fog volumes.
-- Run: blackplayer --level levels/systems.blevel  (grep "[systest]")
local T = {}
local pass, fail = 0, 0
local function check(name, cond)
  if cond then pass = pass + 1; print("[systest] PASS " .. name)
  else fail = fail + 1; print("[systest] FAIL " .. name) end
end
local function approx(a, b, eps) return math.abs((a or 0) - (b or 0)) <= (eps or .01) end
local ctrlStage, ctrlT, dnX = 0, 0, nil
local function finish()
  print(string.format("[systest] DONE pass=%d fail=%d", pass, fail))
  game.quit()   -- self-terminate (CI-friendly)
end
local function hasText(s, sub) return s ~= nil and string.find(tostring(s), sub, 1, true) ~= nil end
local function traceHas(sub)
  for _, line in ipairs(vsdbg.trace()) do if hasText(line, sub) then return true end end
  return false
end

function T:start()
  local pl = ent.find("Player")
  check("player exists", pl ~= nil)

  -- spline (CPath + point children in this level)
  local sp = ent.find("SplinePath")
  check("spline entity exists", sp ~= nil)
  if sp then
    local len = spline.length(sp)
    check("spline length sane (" .. tostring(len) .. ")", len > 5 and len < 30)
    local p1 = ent.child(sp, "Point1")
    local ex, ey, ez = ent.pos(p1)
    local px, py, pz = spline.point(sp, 0)
    check("spline point(0) == first control point", approx(px, ex, .02) and approx(py, ey, .02) and approx(pz, ez, .02))
    local tx, ty, tz = spline.tangent(sp, .5)
    check("spline tangent normalized", approx(math.sqrt(tx * tx + ty * ty + tz * tz), 1, .05))
    local ax = spline.at(sp, len * .5)
    check("spline at(dist) returns a point", ax ~= nil)
  end

  -- fog volume component property round-trips through the inspector model
  local mist = ent.find("MistVolume")
  check("fog volume density", mist ~= nil and approx(ent.get(mist, "Fog Volume", "Density"), .6, .001))

  -- world streaming: add a small level under a tag, then unload it
  local before = #ent.all("")
  check("stream add", game.stream("levels/streamadd.blevel", "systest"))
  check("stream add grew world by 3", #ent.all("") == before + 3)
  check("stream unload removes 3", game.unstream("systest") == 3)

  -- inventory
  local Inv = loadscript("scripts/inventory.lua")()
  Inv.loadDB("items.json")
  Inv.clear(pl)
  Inv.give(pl, "brass_key", 2)
  check("inventory count", Inv.count(pl, "brass_key") == 2)
  check("inventory has", Inv.has(pl, "brass_key", 2))
  Inv.take(pl, "brass_key", 1)
  check("inventory take", Inv.count(pl, "brass_key") == 1)
  check("inventory weight", approx(Inv.weight(pl), .2, .001))
  Inv.save(pl); Inv.clear(pl); Inv.load(pl)
  check("inventory save/load roundtrip", Inv.count(pl, "brass_key") == 1)

  -- quest framework (talk -> collect via inventory hook -> reach)
  local Q = loadscript("scripts/quest.lua")()
  Q.load("quests.json")
  Q.bindInventory(Inv)
  check("quest start", Q.start(pl, "harbour_errands"))
  check("quest objective step 1", hasText(Q.objectiveText(pl), "Mira"))
  Q.advance(pl, "talk", "Mira")
  check("quest objective step 2", hasText(Q.objectiveText(pl), "brass keys"))
  Inv.give(pl, "brass_key", 2)  -- hook advances the collect step
  check("quest objective step 3", hasText(Q.objectiveText(pl), "guard post"))
  Q.advance(pl, "reach", "GuardPost")
  check("quest completes", Q.isDone(pl, "harbour_errands"))

  -- dialogue node effects (give + flag) applied on node entry
  _G.BI = Inv; _G.BQ = Q
  Q.start(pl, "harbour_errands")
  local Dlg = loadscript("scripts/dialogue.lua")()
  local d = Dlg.play(pl, "dialogues/sys_test.dlg.json")
  check("dialogue effects give item", Inv.count(pl, "old_map") == 1)
  check("dialogue effects set flag", save.get("met_mira") == 1)
  check("dialogue transcript", d.transcript[1] ~= nil and hasText(d.transcript[1], "Mind the crates"))

  -- behaviour tree: selector gating, repeat counting, cooldown clock
  local AI = loadscript("scripts/ai.lua")()
  local bb = AI.attach(pl, { type = "selector", children = {
    { type = "condition", key = "hasTarget", value = true },
    { type = "action", name = "idle", fn = function(e, b) b.idle = true; return "success" end },
  } })
  AI.update(pl, .016)
  check("bt selector falls through to idle", bb.idle == true and bb._status == "success")
  bb.idle = false; bb.hasTarget = true
  AI.update(pl, .016)
  check("bt selector stops at true condition", bb.idle == false and bb._status == "success")
  local bb2 = AI.attach(pl, { type = "repeat", times = 2, child = { type = "action", fn = function(e, b) b.n = (b.n or 0) + 1; return "success" end } })
  check("bt repeat tick 1 running", AI.update(pl, .016) == "running" and bb2.n == 1)
  check("bt repeat tick 2 success", AI.update(pl, .016) == "success" and bb2.n == 2)

  -- steering math
  local svx, svz, sd = AI.seek(0, 0, 3, 4, 5, 2)
  check("steer seek full speed", approx(svx, 3, .01) and approx(svz, 4, .01) and approx(sd, 5, .01))
  local avx = AI.seek(0, 0, .5, 0, 5, 2)
  check("steer seek arrive slows", approx(avx, 1.25, .01))

  -- visual script debugger: breakpoint -> step one node -> continue
  local VS = loadscript("scripts/vscript.lua")()
  vsdbg.reset(); vsdbg.setBreak("n3", true); vsdbg.breakMode(true)
  local vs = VS.play("scripts/test_vs.vs.json", { trace = true })
  for _ = 1, 50 do if not vs:update(.016) then break end end
  check("vs breakpoint pauses before n3", vs.vars.x == 1 and traceHas("at n3"))
  vsdbg.step()
  for _ = 1, 50 do if not vs:update(.016) then break end end
  check("vs step runs exactly one node", vs.vars.x == 2)
  vsdbg.breakMode(false)
  for _ = 1, 50 do if not vs:update(.016) then break end end
  check("vs runs to completion", vs.done == true and vs.vars.done == 1)
  vsdbg.reset()

  -- localization with English fallback
  loc.set("en")
  check("loc en", loc.t("hello") == "Hello")
  loc.set("fr")
  check("loc fr", loc.t("hello") == "Bonjour")
  check("loc falls back to en", loc.t("only_en") == "English only")
  loc.set("en")

  -- analytics queue + flush
  analytics.track("systest", { x = 1 })
  check("analytics pending", analytics.pending() >= 1)
  check("analytics flush writes", analytics.flush() >= 1 and analytics.pending() == 0)

  -- texture streaming knobs
  check("texBudget set/get", gfx.texBudget(512) == 512)
  local used, budget, cached, pooled, evicted = gfx.texStats()
  check("texStats sane", type(used) == "number" and budget == 512 and cached >= 0 and pooled >= 0 and type(evicted) == "number" and evicted >= 0)
  check("texPrefetch accepted", gfx.texPrefetch("tex/asphalt_04_col.btex") == true)
  gfx.texBudget(0)

  -- facial emotion presets (no crash on a rigged character)
  local dn = ent.find("Dancer")
  anim.emotion(dn, "joy", 1)
  check("anim.emotion on rigged character", dn ~= nil)

  -- networking plumbing (no peer in this test)
  check("net role none when idle", net.role() == "none" and net.peers() == 0 and net.ping() == -1)

  check("game.preset", game.preset ~= nil and #game.preset() > 0)
  check("game.define GLASSHOUSE", game.define("GLASSHOUSE") == true)
  check("game.defines count", #game.defines() >= 1)
  -- save format versioning: dormant migrator + version reporting (E2E in mig_test)
  check("save format version", save.version() == 2)
  check("save loadedVersion none pre-load", save.loadedVersion() == -1)
  _G.onSaveMigrate = function(st, fromV) st.migrated_from = fromV; return st end
  save.set("mig_probe", 7)
  check("save migrator dormant without load", save.get("mig_probe") == 7 and save.get("migrated_from") == nil)
  -- face graph (text+audio+emotion nodes) and Audio2Face-style clip playback
  check("anim.faceGraph loads", anim.faceGraph(dn, "face/greeting.face.json") == true)
  local _fj, _fl, fb = anim.faceState(dn)
  check("face graph emotion drives brow", fb ~= nil and fb > .1)
  check("anim.faceStream loads A2F clip", anim.faceStream(dn, "face/test_sine.face.json") == true)
  anim.faceStop(dn)
  check("anim.faceGraph missing file rejected", anim.faceGraph(dn, "face/nope.face.json") == false)
  -- animation-controller parameters
  anim.param(dn, "Speed", 2.5)
  check("anim.param round-trip", anim.param(dn, "Speed") == 2.5)
  check("anim.state is a string", type(anim.state(dn)) == "string")
  -- animation controller: graph switch + state/param transitions (verified over the next frames in update)
  dnX = dn
  check("anim.graph switch", anim.graph(dn, "anim/controller_test.json") == "anim/controller_test.json" and anim.graph(dn) == "anim/controller_test.json")
  anim.param(dn, "Move", 1)
  ctrlStage = 1

  -- master volume: the main-menu Settings page drives this same call
  sound.master(0.42)
  check("sound.master set/get", approx(sound.master(), 0.42, .001))
  sound.master(0.8)
  check("gfx.glitch set/get", approx(gfx.glitch(0.35), 0.35, .001) and approx(gfx.glitch(), 0.35, .001))
  gfx.glitch(0)
  weather.set("rain")
  check("weather.set/get", weather.get() == "rain")
  if ctrlStage == 0 then finish() end   -- otherwise update() finishes after the controller checks
end

function T:update(dt)
  if ctrlStage == 0 then return end
  ctrlT = ctrlT + dt
  if ctrlStage == 1 and ctrlT > .4 then
    check("weather wetness rises in rain", weather.wet() > 0.08)
    weather.set("clear")
    check("controller Idle->DanceFast on Move>0.5", anim.state(dnX) == "DanceFast")
    anim.param(dnX, "Move", 0)
    ctrlStage, ctrlT = 2, 0
  elseif ctrlStage == 2 and ctrlT > .4 then
    check("controller DanceFast->Idle on Move<0.5", anim.state(dnX) == "Idle")
    ctrlStage = 0
    finish()
  end
end

return T
