; SpaceMaid Windows installer (Inno Setup 6).
; Built by .github/workflows/release.yml with:
;   ISCC.exe /DVersion=1.0.2-alpha /DStagingDir=<staged files> /DOutputDir=<dist> SpaceMaid.iss
; The installer is UNSIGNED: no Authenticode certificate exists yet,
; so Windows SmartScreen may warn on first run. INSTALL-Windows.txt
; and the release notes state this plainly. Do not add a SignTool
; directive until a real certificate exists (docs/SIGNING.md).

#ifndef Version
  #define Version "1.0.2-alpha"
#endif
#ifndef StagingDir
  #define StagingDir "stage"
#endif
#ifndef OutputDir
  #define OutputDir "dist"
#endif

[Setup]
AppId={{7E3A1C94-4B2D-4F6A-9C51-53504143454D}
AppName=SpaceMaid
AppVersion={#Version}
AppPublisher=TizWildin Entertainment
AppPublisherURL=https://garebear99.github.io/SpaceMaid/
AppSupportURL=https://github.com/GareBear99/SpaceMaid/issues
AppUpdatesURL=https://github.com/GareBear99/SpaceMaid/releases
DefaultDirName={autopf}\SpaceMaid
DefaultGroupName=SpaceMaid
DisableProgramGroupPage=yes
LicenseFile={#StagingDir}\LICENSE.txt
OutputDir={#OutputDir}
OutputBaseFilename=SpaceMaid-v{#Version}-Windows-x64-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
UninstallDisplayName=SpaceMaid {#Version}
VersionInfoVersion=1.0.2.0
VersionInfoCompany=TizWildin Entertainment
VersionInfoDescription=SpaceMaid reverb VST3 and Standalone installer
VersionInfoProductName=SpaceMaid
VersionInfoProductVersion=1.0.2.0

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut for SpaceMaid Standalone"; GroupDescription: "Additional shortcuts:"; Flags: unchecked

[Files]
; VST3 bundle goes to the standard system VST3 folder so every DAW finds it.
Source: "{#StagingDir}\SpaceMaid.vst3\*"; DestDir: "{commoncf64}\VST3\SpaceMaid.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
; Standalone app and docs go to Program Files\SpaceMaid.
Source: "{#StagingDir}\SpaceMaid.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StagingDir}\INSTALL-Windows.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StagingDir}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\SpaceMaid Standalone"; Filename: "{app}\SpaceMaid.exe"
Name: "{group}\SpaceMaid Install Guide"; Filename: "{app}\INSTALL-Windows.txt"
Name: "{autodesktop}\SpaceMaid Standalone"; Filename: "{app}\SpaceMaid.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\SpaceMaid.exe"; Description: "Launch SpaceMaid Standalone"; Flags: nowait postinstall skipifsilent unchecked

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\SpaceMaid.vst3"
