; Build: iscc Installer\setup.iss   (after building Release)
#define AppName "THE DIVINE TOUCH"
#define AppVersion "0.1.0"
#define Art "..\build\DivineTouch_artefacts\Release"

[Setup]
AppId={{6F1C2B7E-9E0B-4B6A-9C53-7D1B0E3A1D42}
AppName={#AppName}
AppVersion={#AppVersion}
VersionInfoVersion={#AppVersion}
AppPublisher=PROD. ERR3ONTHEBEAT
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=..\Builds
OutputBaseFilename=THE_DIVINE_TOUCH_SETUP
WizardStyle=modern
WizardImageFile=wizard.bmp
WizardSmallImageFile=small.bmp
DisableWelcomePage=no
DisableDirPage=no
Compression=lzma2
SolidCompression=yes
; User presets live in %APPDATA%\TheDivineTouch and are never touched by install or uninstall.

[Types]
Name: "full"; Description: "VST3 + Standalone"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin (factory presets built in)"; Types: full custom
Name: "app"; Description: "Standalone application"; Types: full custom

[Tasks]
Name: "desktop"; Description: "Create a desktop shortcut"; Components: app; Flags: unchecked

[Files]
Source: "{#Art}\VST3\{#AppName}.vst3\*"; DestDir: "{commoncf64}\VST3\{#AppName}.vst3"; Components: vst3; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#Art}\Standalone\{#AppName}.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
Source: "..\Documentation\MANUAL.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppName}.exe"; Components: app
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppName}.exe"; Tasks: desktop
