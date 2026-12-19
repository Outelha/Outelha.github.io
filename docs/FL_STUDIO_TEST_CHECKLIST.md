# SHOBEATS FX 0.8 – FL Studio manual test checklist

Everything below must be done by a person in FL Studio on Windows. None of it has been tested
yet; automated tests (pluginval, the lifecycle host, unit tests) do not replace it.

**Before you start**

1. Install with `ShobeatsFX-0.8.0-Windows-x64-Setup.exe` (or copy `ShobeatsFX.vst3` from the
   zip to `C:\Program Files\Common Files\VST3\`). See `INSTALL.md`.
2. FL Studio: *Options > Manage plugins > Find installed plugins*. SHOBEATS FX appears under
   *Effects* (vendor SHOBEATS).
3. Keep one FL Studio project saved with **0.7** that uses SHOBEATS FX with several presets
   (including a Sound Lab preset and a chain you reordered). You will reopen it in step 6.
4. Note your FL Studio version and audio device settings (sample rate, buffer size) for the report.

Mark each line **Pass / Fail / Notes**. For a failure, note what you did just before it and
whether FL Studio froze, crashed or showed an error.

| # | Test | How | Expected |
| --- | --- | --- | --- |
| 1 | Load | Add SHOBEATS FX to a mixer insert while a loop plays | Loads without a pause; sound passes; meters move |
| 2 | Remove from the mixer (the 0.7 crash fix) | Right-click the slot > *Delete*, while playing and while stopped; repeat 10 times; also *Replace* it with another plugin | No crash, no freeze, ever |
| 3 | Open and close the editor | Open/close the window 20 times quickly, also while playing; resize it | No crash; no stuck window; drawing correct |
| 4 | Preset loading | Load factory presets, Sound Lab presets and an imported preset while playing | No clicks or volume jumps; the name in the display changes |
| 5 | Sound Lab presets | Browse all 10 Lab categories; rate one, favourite one, hide one; restart FL Studio | All load; ratings, favourites and hidden flags are kept |
| 6 | 0.7 project reopens | Open the project saved with 0.7 | Every instance shows the same presets and settings and **sounds the same** as before; Pitch, EQ, Width are off; no modulation |
| 7 | Save and reopen (0.8) | Set Pitch +7, EQ, Width, two modulation slots; save; close FL Studio; reopen | Every setting is back exactly |
| 8 | Automation | Automate a pedal knob, a Global-page knob (e.g. EQ Low) and Global Mix; play | Moves smoothly, no zipper noise; a modulated knob moves the sound but its saved value does not change |
| 9 | **Pitch latency** | Put a drum loop on two inserts, one with SHOBEATS FX (all pedals off, Pitch on, 0 st), one without; play both, mixed | No flam or phasing: FL Studio compensates the ~23 ms. Hover over the plugin's latency in FL Studio's mixer (or *Plugin options > Processing*) to see it |
| 10 | Pitch switched during playback | Click Pitch on and off while playing | A short dip, no click. Note what FL Studio does with the latency change: re-aligns at once, only after stop/play, or not at all |
| 11 | Pitch in an export | Export a song section with Pitch on (WAV, 48 kHz) and compare with the same section played live | The export is time-aligned with the other tracks; no gap at the start |
| 12 | Multiple instances | Use 8 or more instances on different inserts, different presets, then delete them one by one | No crash; CPU meter reasonable; each instance keeps its own settings |
| 13 | FX chain reordering | Drag pedals into a different order while playing; save, reopen | Click-free change; the order is saved |
| 14 | Global / Mod interface | Open *Global / Mod*: Pitch, EQ (curve follows the knobs), Width (correlation meter moves), both LFOs (sync on and off), envelope, macros, all 8 matrix slots | Every control works and is saved; the activity lights move with the LFOs |
| 15 | Tempo sync | Change the project tempo; use synced Delay, Reverse, Tremolo and a synced LFO | They follow the new tempo |
| 16 | Audio export | Export a project using all pedals and modulation (normal and *HQ for all plugins*) | Matches live playback; no glitches, no silence, no NaN-type noise bursts |
| 17 | Sample rates | Repeat 1, 9 and 16 at 44.1 kHz and 96 kHz | Same behaviour |
| 18 | Uninstall | Run the uninstaller (*Settings > Apps*); check `%APPDATA%\SHOBEATS\SHOBEATS FX\` | The plugin is gone; your saved and imported presets are still there |

**Send back:** the table with Pass/Fail/Notes, your FL Studio version, sample rate and buffer
size, and for any crash the file `%LOCALAPPDATA%\CrashDumps\*.dmp` if one was written (the CI
artifact `ShobeatsFX-PDB-Windows-x64-Release` contains the symbols to decode it).
