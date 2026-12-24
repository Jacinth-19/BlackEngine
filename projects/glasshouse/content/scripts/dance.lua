-- Cycles the dancer through her three seamless routines (NeDO-Web-Sim: Dance 1/2/3).
local Dance = {}
local DANCE = { "dance_01", "dance_03", "dance_04" }
function Dance:start() self.i, self.t = 1, 0 end
function Dance:update(dt)
  self.t = self.t + dt
  if self.t > 9 then self.t, self.i = 0, self.i % 3 + 1; anim.play(self.entity, DANCE[self.i]) end
end
return Dance
