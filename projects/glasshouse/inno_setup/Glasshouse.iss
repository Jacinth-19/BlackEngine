; Glasshouse — Inno Setup installer script (Windows PC export)
; Build the Windows player first (editor Tools > Build profiles > Windows,
; or: cmake --build build/winzig -j2 --target blackplayer, then copy the exe
; to <engine>/bin/blackplayer.exe), then compile with Inno Setup 6/7:
;   ISCC.exe Glasshouse.iss
; Override paths with ISCC /DBinExe=... /DAppVersion=1.0.1
; Signed builds: define the Sign Tool in the Inno IDE (Tools > Configure
; Sign Tools) named "mysign", then compile:  ISCC /DSIGNTOOL=1 Glasshouse.iss
; See README.md in this folder for the full signing walkthrough.

#ifndef BinExe
  #define BinExe "..\..\..\bin\blackplayer.exe"
#endif
#ifndef AppVersion
  #define AppVersion "1.0"
#endif
#ifndef AppName
  #define AppName "Glasshouse"
#endif

[Setup]
AppId={{5664E3AA-9886-449C-99B9-FA6229C5E16B}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Black Engine
AppPublisherURL=https://polyhaven.com
DefaultDirName={localappdata}\Programs\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir=..\dist_installer
OutputBaseFilename={#AppName}Setup{#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
MinVersion=10.0
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\{#AppName}.exe
LicenseFile=License.txt
#ifdef SIGNTOOL
SignTool=mysign
#endif

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; The player binary (renamed Glasshouse.exe). signonce: if a SignTool is
; configured, sign it during compilation unless it is already signed.
Source: "{#BinExe}"; DestDir: "{app}"; DestName: "{#AppName}.exe"; Flags: ignoreversion signonce
; Project definition at the app root: the player finds black.project.json in
; its working directory (the shortcut sets WorkingDir={app}).
Source: "..\black.project.json"; DestDir: "{app}"; Flags: ignoreversion
; Engine content (SPIR-V shaders, fonts, cloth data) -> {app}\content
Source: "..\..\..\content\*"; DestDir: "{app}\content"; Flags: ignoreversion recursesubdirs createallsubdirs
; Project content (levels, cooked models/textures, scripts, audio) merges
; into the same content folder (disjoint file names by construction).
Source: "..\content\*"; DestDir: "{app}\content"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: "*.autosave,*.autosave.*"
; Third-party notices shipped with the game.
Source: "..\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppName}.exe"; WorkingDir: "{app}"; Comment: "{#AppName} — a Black Engine adventure prototype"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppName}.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppName}.exe"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent; WorkingDir: "{app}"

[UninstallDelete]
; Per-user saves/settings live under the install dir (saved\settings.json,
; save slots). Remove only the engine-managed save folder on uninstall.
Type: filesandordirs; Name: "{app}\saved"
