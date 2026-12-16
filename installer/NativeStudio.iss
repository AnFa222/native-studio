; Inno Setup script. CI runs: iscc /DAppVersion=<x.y.z> installer\NativeStudio.iss  (expects the staged app in .\package)
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

[Setup]
AppId={{6F0C7D2A-5B7E-4B8C-9C61-4E5A0D7E2B11}
AppName=Native Studio
AppVersion={#AppVersion}
AppPublisher=Native Tools
DefaultDirName={autopf}\Native Studio
DefaultGroupName=Native Studio
DisableProgramGroupPage=yes
OutputDir=.
OutputBaseFilename=NativeStudio-Setup-x64
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
UninstallDisplayIcon={app}\bin\Native Studio.exe
WizardStyle=modern

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
Source: "..\package\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{group}\Native Studio"; Filename: "{app}\bin\Native Studio.exe"
Name: "{autodesktop}\Native Studio"; Filename: "{app}\bin\Native Studio.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\bin\Native Studio.exe"; Description: "Launch Native Studio"; Flags: nowait postinstall skipifsilent
