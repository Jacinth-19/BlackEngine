# Black Engine plugins

Plugins are small shared libraries (.so / .dll / .dylib) that extend the
editor, the player and Lua at runtime — components, editor tools and Lua
functions, all without recompiling the engine.

## Where plugins live

Built plugins are loaded automatically at startup from:

- `<project>/plugins/` (next to your black.project.json)
- `./plugins/` (next to the working directory)
- `<engine>/bin/plugins/` (engine-bundled plugins, e.g. the Hello example)

Drop the built library file in one of those folders and restart the editor
or player. On Android, arbitrary code loading is not supported, so plugins
are a desktop-only feature.

## Writing your own plugin

1. Copy `plugins/template/plugin_template.cpp`.
2. Include only `runtime/plugins.h` — it is dependency-free (no engine
   headers needed). Your plugin receives a `BlackHost*` table of function
   pointers from the engine in its entry point.
3. Export one C function:

   ```c
   extern "C" void black_plugin_init(BlackHost* h) { /* register things */ }
   ```

   On Windows, mark it `__declspec(dllexport)`; on Linux/macOS the CMake
   example or `-fvisibility=default` handles it.
4. Register any of:
   - **Lua functions**: `h->lua_reg(nullptr, "mylib", "greet", fn, ud)` makes
     `mylib.greet(...)` available in every game script. Your function gets
     `(void* lua_State, void* ud)`; use `h->lua_num/str/push_*` helpers.
   - **Components**: `h->register_component("Name", schemaJson, create,
     update, destroy, ud)`. The schema is a JSON array describing the fields
     the editor inspector will show:
     `[{"name":"speed","type":"float","default":2.0,"min":0,"max":20}]`
     Types: `float`, `int`, `bool`, `string`, `color` (stored as [r,g,b]).
     Components appear in the inspector's **Add component** menu, their field
     values are saved inside `.blevel` files (`pluginComponents`), and their
     `update` runs every frame in play mode *and* in edit mode.
   - **Tools**: `h->register_tool("My Tool", fn, ud)` adds a Tools-menu entry.
5. Access entity fields from your component with
   `h->field_num(ent, pcomp, "speed", 2.0)` / `h->set_field_num(...)` etc.

## Building

With CMake (recommended): copy the `plugin_hello` target in the engine's
CMakeLists and point it at your source. By hand on Linux:

```
g++ -O2 -fPIC -shared -I src plugins/src/hello.cpp -o bin/plugins/black_hello.so
```

Windows (MSVC): `cl /LD /I src plugins\hello.cpp /Fe:bin\plugins\black_hello.dll`
macOS: `clang++ -O2 -fPIC -shared -I src plugins/src/hello.cpp -o bin/plugins/black_hello.dylib`

## Host API summary (BlackHost, ABI v1)

Logging: `log(msg)`.
Lua: `lua_reg`, `lua_top`, `lua_num(L,i,def)`, `lua_str(L,i,def)`,
`lua_push_num/str/bool`.
Entities: `ent_count`, `ent_find(name)`, `ent_spawn_box(name,x,y,z,sx,sy,sz,
bodyType)`, `ent_get_pos(id,xyz[3])`, `ent_set_pos`, `ent_rotate_y(id,rad)`.
Effects: `burst(...)`, `play_sound(name,vol,pitch)`.
Components: `register_component`, `field_num/str/bool`,
`set_field_num/str`. Tools: `register_tool`.

If a level uses a component whose plugin is missing, the entity still loads
and its data is preserved; it just does nothing until the plugin returns.

The bundled example is `plugins/src/hello.cpp` (Lua `hello.greet()`,
`hello.count()`, a **Bouncer** component, and a **Make Bouncer Box** tool).
