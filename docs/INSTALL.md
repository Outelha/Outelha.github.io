# Installing SHOBEATS FX

- Windows 10/11 64-bit: VST3 (this page, first part).
- macOS: VST3 and Audio Unit, universal (Apple Silicon and Intel), from branch
  `claude/macos-0.8-universal`; see [macOS](#macos) below. There is no AAX version.

# Windows 64-bit, VST3

Requirements: Windows 10 or 11, 64-bit, and a 64-bit host that loads VST3 plugins.

## With the installer

1. Close your DAW.
2. Run `ShobeatsFX-0.8.0-Windows-x64-Setup.exe` and accept the administrator prompt (the
   plugin goes to a system folder).
   The installer is currently **not code-signed**, so Windows SmartScreen may show
   *"Windows protected your PC"*. Choose *More info > Run anyway* only if you downloaded the
   file from SHOBEATS.
3. The plugin is installed to `C:\Program Files\Common Files\VST3\ShobeatsFX.vst3`.
4. Open your DAW and rescan plugins. FL Studio: *Options > Manage plugins > Find installed
   plugins*; SHOBEATS FX appears under *Effects*.

Upgrading: run the new installer over the old version. Your presets are kept.

## Without the installer (zip)

1. Unzip `ShobeatsFX-0.8.0-Windows-x64.zip`.
2. Copy the folder `ShobeatsFX.vst3` (the whole folder) to
   `C:\Program Files\Common Files\VST3\`.
3. Rescan plugins in your DAW.

## Your presets and settings

Saved presets, imported presets and Sound Lab ratings are stored in
`%APPDATA%\SHOBEATS\SHOBEATS FX\` (paste this into the Explorer address bar). Installing,
upgrading and uninstalling never change this folder. Back it up to move your presets to
another computer.

## Uninstalling

*Settings > Apps > Installed apps > SHOBEATS FX > Uninstall*. This removes only the plugin.
To also remove your presets, delete `%APPDATA%\SHOBEATS\SHOBEATS FX\` yourself.

## Latency

SHOBEATS FX reports its latency to the host: 6 samples normally, about 23 ms more while the
Pitch module is switched on. Hosts with delay compensation (FL Studio included) keep tracks in
time automatically.

# macOS

Requirements: macOS 11 or later (built for 11.0; only the macOS version of the CI runners has
been tested, see `docs/MACOS_PORT_AUDIT.md`), Apple Silicon or Intel, a host that loads VST3
or Audio Units.

## With the package

1. Quit your DAW.
2. Open `SHOBEATS-FX-0.8.0-macOS-Universal.pkg`. Development builds are **not signed or
   notarized**: macOS refuses a double-click. Control-click the file, choose *Open*, then
   *Open* again. Only do this for a file you received from SHOBEATS. A release for customers
   must be signed and notarized first.
3. Installed to `/Library/Audio/Plug-Ins/VST3/ShobeatsFX.vst3` and
   `/Library/Audio/Plug-Ins/Components/ShobeatsFX.component` (you can untick one of them
   under *Customize*).
4. Open your DAW. Logic Pro checks new Audio Units at start-up; other hosts may need a rescan.

Upgrading: run the new package; it replaces both bundles and keeps your presets.

## Without the package (zip)

Unzip `SHOBEATS-FX-0.8.0-macOS-Universal.zip`, then copy `ShobeatsFX.vst3` to
`/Library/Audio/Plug-Ins/VST3/` and `ShobeatsFX.component` to
`/Library/Audio/Plug-Ins/Components/` (Finder: *Go > Go to Folder…*). Copy the whole bundles.

## Presets on macOS

`~/Library/Application Support/SHOBEATS/SHOBEATS FX/` (Finder: *Go > Go to Folder…*), with
the same `Presets/`, `Imported/` and `Approved/` folders as on Windows. Preset `.json` files
from Windows can be copied into `Presets/` as they are.

## Uninstalling on macOS

Run `uninstall.sh` from the zip (`bash uninstall.sh` in Terminal) or delete the two bundles
above. Your presets are kept; delete `~/Library/Application Support/SHOBEATS/SHOBEATS FX/`
yourself to remove them too.
