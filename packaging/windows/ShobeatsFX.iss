; SHOBEATS FX - Windows x64 installer (Inno Setup 6).
;
; Built by .github/workflows/build-windows.yml:
;   iscc /DAppVersion=0.8.0 /DBundleDir=<...>\ShobeatsFX.vst3 /DOutputDir=<...> ShobeatsFX.iss
;
; What it does:
;   - installs the VST3 bundle to C:\Program Files\Common Files\VST3\ShobeatsFX.vst3
;     (the standard VST3 folder every Windows host scans, FL Studio included);
;   - never touches user data: saved presets, imported presets and curation live in
;     %APPDATA%\SHOBEATS\SHOBEATS FX\ and are kept on install, upgrade and uninstall;
;   - uninstall removes only the files this installer copied.
;
; The AppId below must never change: it is how upgrades find the previous installation.
; The installer is unsigned unless the CI signing step runs with a real certificate.

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef BundleDir
  #define BundleDir "..\..\build\ShobeatsFX_artefacts\Release\VST3\ShobeatsFX.vst3"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\build\installer"
#endif

[Setup]
AppId={{7012636B-10E8-4C1F-BE69-E0280F6EF44A}
AppName=SHOBEATS FX
AppVersion={#AppVersion}
AppVerName=SHOBEATS FX {#AppVersion}
AppPublisher=SHOBEATS
VersionInfoVersion={#AppVersion}
VersionInfoCompany=SHOBEATS
VersionInfoDescription=SHOBEATS FX VST3 installer
VersionInfoProductName=SHOBEATS FX
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
DirExistsWarning=no
UsePreviousAppDir=no
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=admin
MinVersion=10.0
OutputDir={#OutputDir}
OutputBaseFilename=ShobeatsFX-{#AppVersion}-Windows-x64-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=SHOBEATS FX {#AppVersion}
UninstallFilesDir={commonappdata}\SHOBEATS\Uninstall\ShobeatsFX
CloseApplications=yes
RestartApplications=no
InfoBeforeFile=INSTALL_NOTES.txt

[Files]
; The whole bundle folder; replaced on upgrade.
Source: "{#BundleDir}\*"; DestDir: "{commoncf64}\VST3\ShobeatsFX.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[InstallDelete]
; A previous version's binary is replaced cleanly (never user data).
Type: filesandordirs; Name: "{commoncf64}\VST3\ShobeatsFX.vst3\Contents\x86_64-win"

[UninstallDelete]
; Only the plugin bundle. %APPDATA%\SHOBEATS (user presets) is deliberately not listed.
Type: dirifempty; Name: "{commoncf64}\VST3\ShobeatsFX.vst3\Contents\Resources"
Type: dirifempty; Name: "{commoncf64}\VST3\ShobeatsFX.vst3\Contents"
Type: dirifempty; Name: "{commoncf64}\VST3\ShobeatsFX.vst3"
