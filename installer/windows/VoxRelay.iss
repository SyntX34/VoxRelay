; Inno Setup Script for VoxRelay
; Developed by SyntX34 - Copyright (C) 2026 SyntX34

#ifndef MyAppVersion
  #define MyAppVersion "1.2.1"
#endif
#ifndef MyArch
  #define MyArch "x64"
#endif
#ifndef MyAppExeName
  #define MyAppExeName "voxrelay-gui.exe"
#endif
#ifndef MySourceDir
  #define MySourceDir "..\..\dist\stage-x64"
#endif
#ifndef MyOutputDir
  #define MyOutputDir "..\..\dist\out-x64"
#endif

#define MyAppName "VoxRelay"
#define MyAppPublisher "SyntX34"
#define MyAppURL "https://github.com/SyntX34/VoxRelay"

[Setup]
AppId={{8E3F1A7B-4C92-4D15-9A62-7B5E2C41F089}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}/issues
AppUpdatesURL={#MyAppURL}/releases
AppCopyright=Copyright (C) 2026 SyntX34. Licensed under LGPL-3.0.
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
AllowNoIcons=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir={#MyOutputDir}
OutputBaseFilename=VoxRelaySetup-{#MyAppVersion}-{#MyArch}
SetupIconFile=..\..\resources\icons\voxrelay.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
LicenseFile=..\..\LICENSE
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "addpath"; Description: "Add voxrelay to user PATH"; GroupDescription: "System Integration:"

[Files]
Source: "{#MySourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName} GUI"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent
