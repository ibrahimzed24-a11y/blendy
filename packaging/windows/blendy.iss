; A Windows installer for Blendy. Built by .github/workflows/windows.yml from the same
; commit as the macOS dmg, so the two files he downloads are the same software.

#ifndef AppVersion
  #define AppVersion "0.1.3"
#endif

#define AppName "Blendy"
#define AppPublisher "Ibrahim Zid"

[Setup]
AppId={{7E2C1B54-3E4A-4C1E-9D6B-5A2E1C0F8B31}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
OutputDir=..\..\dist
OutputBaseFilename=Blendy-{#AppVersion}-Windows-x64-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesInstallIn64BitMode=x64compatible
ArchitecturesAllowed=x64compatible
UninstallDisplayIcon={app}\Blendy.exe

[Files]
Source: "..\..\build\Blendy_artefacts\Release\Blendy.exe"; DestDir: "{app}"; Flags: ignoreversion

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\Blendy.exe"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\Blendy.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Blendy.exe"; Description: "Start {#AppName}"; Flags: nowait postinstall skipifsilent
