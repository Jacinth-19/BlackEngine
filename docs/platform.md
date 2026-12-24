# Platform services & crash reporting

## Platform layer (`src/runtime/platform.*`, Lua `plat.*`)

One API (`platform.h`) with interchangeable backends, initialised at startup
from both platform mains (`platformInit(project.name)`, pumped every frame by
`World::update`):

| Backend | When | Storage |
| --- | --- | --- |
| Steamworks | Build defines `BLACK_HAS_STEAMWORKS` (below) and Steam is running | Steam cloud / user stats |
| Local (default) | Always | `platform.json` + `cloud/` files in the save dir |

Lua surface: `plat.available()`, `plat.backend()`, `plat.userName()`,
`plat.setAchievement(id[, on])`, `plat.achievement(id)`, `plat.setStat(name, v)`,
`plat.stat(name)`, `plat.richPresence(text)`, `plat.overlayEnabled()`,
`plat.overlay()`, `plat.cloudWrite(name, string)`, `plat.cloudRead(name)`,
`plat.cloudExists(name)`, `plat.quitRequested()`.

### Enabling the Steam backend

Proprietary SDKs cannot be vendored, so the backend (`platform_steam.cpp`)
only compiles when you supply the SDK:

```
cmake -DBLACK_STEAMWORKS_SDK=/path/to/steamworks_sdk \
      -DBLACK_STEAMWORKS_LIB=/path/to/libsteam_api.so   # .lib/.dll on Windows
```

* App id: `BLACK_STEAM_APPID` env var (defaults to 480, Valve's Spacewar dev
  app - fine for testing; requires a Steam client logged in).
* Achievements map to Steam names `ACH_<id>`; create those in your Steamworks
  partner page. Stats are float stats by name. Rich presence sets `status`.
  Cloud saves use `ISteamRemoteStorage` (enable it for your app).
* Windows: copy `steam_api64.dll` next to the exe.
* Android/console builds keep the local backend (add a backend TU per
  platform implementing the same functions under your SDK's rules).

## Crash reporting (`src/runtime/crash.*`)

`crashInit(appName)` installs handlers for SIGSEGV/SIGABRT/SIGBUS/SIGILL/
SIGFPE (POSIX) or an unhandled-exception filter (Windows). A crash writes
`<save dir>/crashes/crash-<timestamp>.txt` with the reason, fault address,
registers (x86_64/aarch64), a backtrace, uptime and any context registered
with `crashSetContext` (the engine records the current level). The most
recent 20 reports are kept. Nothing is uploaded automatically - point your
own tooling at the `crashes/` directory.

The editor's autosave (`<level>.autosave`) is deliberately left untouched by
a crash, so the scene can be recovered on the next launch.
