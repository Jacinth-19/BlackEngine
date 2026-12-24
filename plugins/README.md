# Plugins

- `src/hello.cpp` — the bundled example plugin (built by CMake as
  `bin/plugins/black_hello.so`). Try it: run the editor, open Tools, pick
  **Make Bouncer Box**, select the box, and add the **Bouncer** component
  from Add component. In Lua: `hello.greet("name")` returns a greeting.
- `template/plugin_template.cpp` — copy this to start your own plugin.
- Full guide: `docs/plugins.md`.
