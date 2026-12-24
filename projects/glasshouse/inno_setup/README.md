# Windows PC export — Inno Setup

`Glasshouse.iss` builds a professional per-user installer
(`dist_installer/GlasshouseSetup<version>.exe`): Start-menu shortcut,
optional desktop icon, uninstaller, LZMA2 compression. The game installs
to `%LOCALAPPDATA%\Programs\Glasshouse` (no admin rights needed) and keeps
settings/saves in `saved\` next to the game.

## Layout the installer produces

```
Glasshouse\            (install dir, also the working directory)
  Glasshouse.exe       <- bin\blackplayer.exe (Windows x86-64 build)
  black.project.json   <- project definition (boot scene, menu, window)
  content\             <- engine content (SPIR-V, fonts) + project content
                          (levels, cooked .bmdl/.btex, scripts, audio)
  licenses\
  saved\               <- created at runtime (settings.json, save slots)
```

The player locates `black.project.json` in its working directory, so the
shortcut's *Start in* folder matters — the script sets `WorkingDir={app}`.

## Build steps

1. Build the Windows player (zig cross-build, from the engine root):

   ```sh
   export BLACK_ZIG=/path/to/zig
   cmake -S . -B build/winzig -DCMAKE_TOOLCHAIN_FILE=tools/zig-toolchain.cmake
   cmake --build build/winzig -j2 --target blackplayer   # -> bin/blackplayer.exe
   ```

   Or in the editor: **Tools → Build profiles → Windows (zig) → Build**.

2. Install Inno Setup 6 or 7 (`winget install JRSoftware.InnoSetup`); the
   compiler is `C:\Program Files (x86)\Inno Setup 6\ISCC.exe`.

3. Compile (from this folder):

   ```powershell
   & "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" Glasshouse.iss
   ```

   Overrides: `/DBinExe=C:\path\blackplayer.exe /DAppVersion=1.0.1`.

## Code signing (recommended)

Unsigned installers trigger Windows SmartScreen warnings. To sign during
compilation (preferred — Inno signs setup.exe, the uninstaller and its
temporary self-copies):

1. In the Inno Setup IDE: **Tools → Configure Sign Tools**, add a tool
   named `mysign` with command:

   ```
   C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\signtool.exe
   sign /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 /sha1 <your-cert-thumbprint> $f
   ```

2. Compile with the switch defined:

   ```powershell
   ISCC.exe /DSIGNTOOL=1 Glasshouse.iss
   ```

   The script then sets `SignTool=mysign` and the `signonce` flag on the
   game exe signs it only if it isn't signed already. Always timestamp
   (the `/tr` RFC 3161 URL above) or signatures expire with the certificate.
   A self-signed cert silences the "unknown publisher" install prompt
   locally but does **not** satisfy SmartScreen reputation — that needs a
   CA-issued (OV/EV) certificate with download history.

Without `/DSIGNTOOL=1` the build is unsigned and everything still works —
expect a SmartScreen "Windows protected your PC" prompt on first run.

## Compiling without Windows (Wine, verified Dec 2026)

`GlasshouseSetup1.0.exe` (27.4 MB, 343 files) was compiled in the Linux
sandbox with ISCC 6.4.0 under Wine — no Windows host needed for the compile
itself (payload verified afterwards with `innoextract --list`). Recipe:

1. Portable Wine-GE build (Lutris `wine-lutris-GE-Proton8-26-x86_64.tar.xz`
   from GloriousEggroll/wine-ge-custom releases). Its wow64 `bin/wine` runs
   32-bit ISCC. (Debian's repackaged wine lacks `zlib1.dll` — don't.)
2. On a multiarch-less 64-bit-only Linux, 32-bit binaries need
   `/lib/ld-linux.so.2`: download Debian `libc6-i386` + `libgcc-s1`/`libstdc++6`
   (i386) debs and extract to a prefix, then
   `patchelf --set-interpreter <prefix>/usr/lib32/ld-linux.so.2 bin/wine` and
   run with `LD_LIBRARY_PATH=<prefix>/usr/lib32:<prefix>/usr/lib/i386-linux-gnu`.
   (Missing `libgcc_s.so.1` otherwise hangs ISCC in the LZMA stage.)
3. Get ISCC without the GUI installer: build
   [innoextract](https://github.com/dscharrer/innoextract) master (supports
   Inno ≤ 6.4.0), extract `innosetup-6.4.0.exe` (jrsoftware/issrc GitHub
   release `is-6_4_0`) — `ISCC.exe` + DLLs land in `app/`.
4. `WINEPREFIX=<prefix> wine app/ISCC.exe Glasshouse.iss` from this folder
   → `../dist_installer/GlasshouseSetup<N>.exe`
   ("Successful compile").

Limits: this verifies compilation and payload, not installation. Running
the produced installer needs a real Windows (or a Wine with the i386
X11/FreeType stack installed) — SmartScreen signing likewise needs a
Windows host with a certificate.

## Versioning

Keep `version` in `black.project.json` (Project Settings) in sync with
`/DAppVersion=`; the installer reads neither automatically. The Android
build uses `android.versionName`/`versionCode` separately via blackdroid.
