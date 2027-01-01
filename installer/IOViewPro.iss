; IOViewPro — Inno Setup 6.3+ script (x64, per-user/per-machine aware).
; Build the app first: tools\build-windows.ps1, then tools\package-inno.ps1.
; Variables injected by package-inno.ps1: AppVersion, AppVersionNumeric, SourceDir, OutputDir.

#ifndef AppVersion
  #define AppVersion "2.0.0"
#endif
#ifndef AppVersionNumeric
  #define AppVersionNumeric "2.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\\build\\windows-release\\deploy"
#endif
#ifndef OutputDir
  #define OutputDir "Output"
#endif

#define AppName "IOViewPro"
#define AppExe "IOViewPro.exe"
#define AppId "{{7B4F6E2A-IOVIEWPRO-4E8A-9F3C-2D1A5B7C9E01}}"

[Setup]
AppId={#AppId}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=IOViewPro contributors
AppPublisherURL=https://github.com/EgorKonstrukt/IOViewPro
AppSupportURL=https://github.com/EgorKonstrukt/IOViewPro/issues
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir={#OutputDir}
OutputBaseFilename=IOViewPro-Setup-{#AppVersion}-x64
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\assets\win32\app.ico
LicenseFile=..\LICENSE
UninstallDisplayName={#AppName} {#AppVersion}
VersionInfoVersion={#AppVersionNumeric}
MinVersion=10.0

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Everything windeployqt staged (exe + Qt DLLs + plugins + icons.qrc assets).
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExe}"; IconFilename: "{app}\{#AppExe}"
Name: "{group}\{cm:UninstallProgram,{#AppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; IconFilename: "{app}\{#AppExe}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
