# Installing SHOBEATS FX (Windows 64-bit, VST3)

Requirements: Windows 10 or 11, 64-bit, and a 64-bit host that loads VST3 plugins. Only
Windows x64 VST3 is built; there is no macOS, AU or AAX version.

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
