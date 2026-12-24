# Save games

Numbered slots (0–999) stored in `<save dir>/saves/slot<N>.json`. Each slot
file contains:

- `blackSave: 1` — format version
- `name`, `level`, `time` (Unix timestamp), `playtime` (seconds played)
- `state` — the Lua-defined serialisable blob (see below)
- `world` — a full world snapshot in the normal level format
  (`World::toJson()`), so entities, transforms and component properties are
  restored exactly as they were when the slot was written

Slot files also sync best-effort to the platform cloud backend (the `plat.*`
layer): writing a slot uploads it, and reading a slot whose local file is
missing falls back to the cloud copy and materialises it locally. Deleting a
slot writes an empty cloud tombstone so a stale cloud copy cannot resurrect
it. (Cloud slot *listing* is not supported by the platform API; `save.slots()`
lists local files.)

## Lua API (`save.*`)

| Function | Description |
| --- | --- |
| `save.write(slot [, name]) -> bool` | Snapshot the world + current session state into a slot. `name` defaults to the existing slot name, or `"Slot N"`. |
| `save.read(slot) -> bool` | Load a slot. Deferred to the end of the frame (like a level reload): the world is replaced from the snapshot and the session state restored **before** scripts restart, so `save.get` works inside `start()`. Returns false if the slot does not exist. |
| `save.exists(slot) -> bool` | True if the slot has a readable local or cloud file. |
| `save.delete(slot) -> bool` | Deletes the local slot file and tombstones the cloud copy. |
| `save.slots() -> table` | Array of `{slot, name, level, time, playtime}` for every local slot, ordered by slot number. |
| `save.meta(slot) -> table\|nil` | Metadata table for one slot. |
| `save.set(key, value)` | Stores a serialisable value in the session state: numbers, strings, booleans and nested tables/arrays (functions and userdata are dropped; a table with a nil hole becomes a string-keyed object). |
| `save.get(key [, default])` | Reads a value back from the session state. |
| `save.clear()` | Empties the session state (e.g. for a new game). |
| `save.playtime() -> number` | Seconds played in this session (restored from the slot on load, then accumulating while the game is playing). |

## Conventions

Snapshot scope: the world snapshot captures everything the level format
captures — entities, hierarchy, transforms and authored component
properties. It does **not** capture transient simulation state (physics
velocities, animation phase, cloth/vfx particles) or variables inside Lua
closures. Put gameplay state that must survive a reload (health, inventory,
quest flags, …) into the session state with `save.set`, typically snapshot
in `update()` or at write time, and read it back with `save.get` in
`start()`:

```lua
function Player:start()
  self.hp = save.get("player.hp", 100)
  ...
end

function Player:saveGame()
  save.set("player.hp", self.hp)
  save.write(1, "Chapter 2")
end
```

Autosave pattern: call `save.write(0, "Autosave")` whenever your game hits a
checkpoint, and `save.read(0)` from a "Continue" menu when `save.exists(0)`.
