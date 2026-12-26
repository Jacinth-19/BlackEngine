-- Batch AK probe: exercise the voxel Lua API on the VoxVol entity.
-- Lib convention: entity id is the first argument (like anim.play/tilemap).
local AK = {}
function AK:start()
  local e = self.entity
  local gx, gy, gz = voxel.size(e)
  local n0 = voxel.count(e)
  local ok1 = voxel.set(e, 16, 12, 16, 2)
  local m1 = voxel.get(e, 16, 12, 16)
  local ok2 = voxel.dig(e, 16, 12, 16)
  local m2 = voxel.get(e, 16, 12, 16)
  local ok3 = voxel.set(e, 16, 12, 16, 5)
  local m3 = voxel.get(e, 16, 12, 16)
  local oob = voxel.get(e, -5, 0, 0)
  local hit = phys.ray(0.5, 40, 0.5, 0, -1, 0, 100)
  print("[aktest2] phys.ray y=" .. tostring(hit and hit.y) .. " ny=" .. tostring(hit and hit.ny) .. " ent=" .. tostring(hit and hit.ent))
  rt.build()
  local rh = rt.raycast(0.5, 40, 0.5, 0, -1, 0, 100)
  local dump = ""
  if rh then for k, v in pairs(rh) do dump = dump .. k .. "=" .. tostring(v) .. " " end end
  print("[aktest2] rt.raycast " .. dump)
  print("[aktest] size=" .. gx .. "x" .. gy .. "x" .. gz .. " solids=" .. n0 ..
        " set=" .. tostring(ok1) .. "/" .. tostring(m1) ..
        " dig=" .. tostring(ok2) .. "/" .. tostring(m2) ..
        " reset=" .. tostring(ok3) .. "/" .. tostring(m3) ..
        " oob=" .. tostring(oob))
end
return AK
