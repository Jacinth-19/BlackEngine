-- nettest.lua — two-process UDP replication demo.
-- Host:  NET_TEST_ROLE=host   blackplayer --level levels/nettest.blevel
-- Client: NET_TEST_ROLE=client NET_TEST_PORT=17777 blackplayer --level levels/nettest.blevel
-- The host orbits the Ball; the client only ever sees it via STATE replication.
local T = {}

function T:start()
  self.role = os.getenv("NET_TEST_ROLE") or "host"
  self.port = tonumber(os.getenv("NET_TEST_PORT") or "17777")
  self.ball = ent.find("Ball")
  -- ownership: only the host owns/drives the Ball. The client is receive-only
  -- (its INPUT packets still go up under the default "client" name).
  if self.role == "host" then net.host(self.port) else net.join("127.0.0.1", self.port) end
  if self.role == "host" then net.me("Ball"); net.track("Ball") end
  self.t = 0; self.tick = 0; self.evt = 0
  print("[nettest] role=" .. self.role .. " port=" .. tostring(self.port))
end

function T:update(dt)
  self.t = self.t + dt
  self.tick = self.tick + dt
  self.evt = self.evt + dt
  if self.role == "host" and self.ball then
    ent.set_pos(self.ball, math.sin(self.t * .7) * 4, 1, math.cos(self.t * .7) * 4)
  end
  local ev, a, b, c, from = net.poll()
  if ev then print("[nettest] event '" .. ev .. "' a=" .. tostring(a) .. " from=" .. tostring(from)) end
  if self.role == "host" and self.evt > 6 then
    self.evt = 0
    net.send("time_sync", self.t, 0, 0)
  end
  if self.tick > 2 then
    self.tick = 0
    local x, y, z = ent.pos(self.ball)
    print(string.format("[nettest] role=%s peers=%d ping=%.1f ball=%.2f,%.2f,%.2f", self.role, net.peers(), net.ping(), x, y, z))
    if self.role == "client" then net.send("hello_from_client", self.t, 0, 0) end
  end
end

return T
