# BlackEngine MCP server

`tools/mcp_server.py` is a stdlib-only [Model Context Protocol](https://modelcontextprotocol.io)
server over stdio (newline-delimited JSON-RPC 2.0). It formalizes what agents
otherwise do by hand with shell commands and player CLI flags: discover the
project, search the Lua API, run levels headlessly (with screenshots), package
games, and drive CI — through one typed tool surface. Modelled on the editor
MCP server in JasperEngine (see [`jasper_engine_check.md`](jasper_engine_check.md)).

## Run it

```bash
python3 tools/mcp_server.py          # speaks MCP on stdin/stdout
python3 tools/mcp_server.py --self-test   # protocol smoke test -> MCP_OK
```

Client config example:

```json
{
  "mcpServers": {
    "blackengine": {
      "command": "python3",
      "args": ["tools/mcp_server.py"],
      "cwd": "/path/to/BlackEngine"
    }
  }
}
```

Repo root is auto-detected (script location, then cwd) or forced with
`BLACKENGINE_ROOT`. Headless runs replicate `tools/ci.sh`'s environment:
sysroot `LD_LIBRARY_PATH`/llvmpipe Vulkan when present, `BLACK_AUDIO_NULL=1`,
and a private Xvfb on `:7` when no `DISPLAY` is set.

## Tools

| Tool | What it does |
|---|---|
| `blackengine_status` | Repo root, player/editor binary presence + sha256, project list, glasshouse summary |
| `blackengine_list_levels` | Every `.blevel` under `projects/*/content/levels` |
| `blackengine_list_scripts` | Every `.lua` under `projects/*/content/scripts` |
| `blackengine_api_search` `{query}` | Grep Lua API registrations in `src/runtime` (e.g. `"cloth."`, `"weather."`) |
| `blackengine_run_level` `{level, frames?, step?, size?, eye?, sim?, shot?, timeout?}` | Headless player run; returns exit code, seconds, output tail, and screenshot hash when `shot` is given |
| `blackengine_package` `{target, project?, out?, player?}` | Prebuilt-player packaging via `tools/package_game.py` (see [`packaging.md`](packaging.md)) |
| `blackengine_verify_package` `{dir}` | Re-hash a packaged dir against its `content-manifest.json` |
| `blackengine_ci_plan` `{changed[]}` | Which CI lanes a change set needs (`tools/ci_plan.py`) |
| `blackengine_run_ci` `{lanes?, skipBuild?, timeout?}` | Run `tools/ci.sh`; returns exit code + `[ci]` summary lines |

`blackengine_run_level` on `levels/systems.blevel` is the quick end-to-end
check (returns the `[systest] DONE pass=… fail=0` line).

## Notes

- **Local dev tool.** `run_level`/`run_ci` execute binaries on this machine by
  design. Bind it to trusted local clients only; don't expose it remotely as-is.
- Long calls are capped (`run_level` 1800 s, `run_ci` honors its `timeout`
  arg, default 1200 s) and return output tails, not unbounded logs.
- CI coverage: `mcp self-test` lane in `tools/ci.sh` (protocol + status +
  discovery + API search + plan), plus manual verification of `run_level`.
