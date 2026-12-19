# SHOBEATS FX 0.8 – manual Mac DAW test checklist

Nothing on this list has been done yet. CI (GitHub Actions) covers automated validation only:
it has no DAW. Tick a line only after doing it on a real Mac, and note the Mac model, chip
(Apple Silicon or Intel), macOS version and DAW version at the top of each test session.

Confidence levels, kept separate in every report:

1. **Compiled** – the GitHub Actions build succeeded.
2. **Automated plugin validation** – auval, pluginval strictness 10, unit tests, lifecycle host.
3. **Host smoke test** – loads and plays in a DAW (this checklist, sections B–E).
4. **Real DAW testing** – a full session in the DAW (all sections), by a person, listening.

Session: Mac ________ chip ________ macOS ________ tester ________ date ________

## A. Install

- [ ] Open `SHOBEATS-FX-0.8.0-macOS-Universal.pkg`. Development builds are **unsigned**:
      macOS blocks a double-click; Control-click > Open > Open. (A signed + notarized release
      opens normally; if it does not, that is a release blocker.)
- [ ] Both bundles exist: `/Library/Audio/Plug-Ins/VST3/ShobeatsFX.vst3` and
      `/Library/Audio/Plug-Ins/Components/ShobeatsFX.component`.
- [ ] Terminal: `auval -v aufx Shfx Shbt` ends with `AU VALIDATION SUCCEEDED`.
- [ ] Zip instead of pkg (on a second Mac or after uninstalling): copy the two bundles by hand,
      as in `INSTALL.txt`; the DAW finds them. (An unsigned zip download is quarantined by macOS;
      this is expected for development builds only.)

## B. Each DAW: find and load

| DAW | Format | Found in plugin list | Loads on a track | GUI opens | Audio passes |
| --- | --- | --- | --- | --- | --- |
| Logic Pro | AU | [ ] | [ ] | [ ] | [ ] |
| FL Studio (macOS) | VST3 | [ ] | [ ] | [ ] | [ ] |
| Ableton Live | VST3 | [ ] | [ ] | [ ] | [ ] |
| Ableton Live | AU | [ ] | [ ] | [ ] | [ ] |
| REAPER | VST3 | [ ] | [ ] | [ ] | [ ] |
| REAPER | AU | [ ] | [ ] | [ ] | [ ] |

Logic Pro: *Settings > Plug-in Manager* shows SHOBEATS FX as "successfully validated"; it is
under *Audio Units > SHOBEATS*. FL Studio: *Options > Manage plugins > Find installed plugins*.
Ableton: enable *Use VST3 Plug-In System Folders* / *Use Audio Units*, then rescan.

## C. Sound and presets (in at least Logic Pro AU and one VST3 host)

- [ ] Play a loop through the default preset: clean, no clicks, no dropouts.
- [ ] Load 10 factory presets and 5 Sound Lab presets from the browser while playing.
- [ ] Switch every one of the 8 pedals on and off while playing; no clicks.
- [ ] Reorder the chain by drag-and-drop while playing.
- [ ] Global / Mod page: LFO on a target, envelope follower, macros move the sound.
- [ ] FX Generator: generate 5 times; each result plays.
- [ ] Save a user preset; it appears in the browser; quit and restart the DAW; it is still there
      and in `~/Library/Application Support/SHOBEATS/SHOBEATS FX/Presets/`.
- [ ] Import a preset (.zip/.fwd/.fmod) and a user preset JSON copied from Windows.

## D. Pitch and latency

- [ ] Pitch off: a track with SHOBEATS FX stays in time with an untreated copy (null test with
      the copy polarity-inverted, all pedals off, Mix 100 %).
- [ ] Pitch on (0 st): the host compensates ~23 ms; the null test still lines up.
- [ ] Switch Pitch on/off while stopped and while playing; note what the host does
      (some hosts only apply the new latency after stopping).
- [ ] Repeat at 44.1, 48, 88.2 and 96 kHz project rates.
- [ ] Tempo change during playback: synced Delay/Tremolo/LFO follow.
- [ ] Automate a knob quickly (drawn automation); no zipper noise or crash.
- [ ] Bypass the plugin in the host while playing: no jump in timing.

## E. Sessions, GUI and instances

- [ ] Save the project, close, reopen: every setting and the current preset name come back.
- [ ] Open and close the GUI 20 times quickly.
- [ ] Resize the window to the smallest and largest size; text stays sharp on a Retina display;
      move the window between a Retina and a non-Retina screen (if available).
- [ ] Trackpad: scroll and drag on knobs, drag-and-drop pedals, two-finger scroll in the browser.
- [ ] 8 instances on 8 tracks, all GUIs open, playing.
- [ ] Delete instances one by one **with their GUI open**, then with it closed, while playing.
      (This is the class of crash fixed for FL Studio on Windows.)
- [ ] Export / bounce the project (offline): the export sounds like playback and is in time.

## F. Logic Pro specifics (AU)

- [ ] Plug-in Manager: *Reset & Rescan Selection* passes.
- [ ] Use SHOBEATS FX on a mono and on a stereo track.
- [ ] Logic's own preset menu (save/recall a .aupreset) restores the sound.
- [ ] Freeze a track with SHOBEATS FX; the frozen audio matches.

## G. Remove

- [ ] Run `uninstall.sh` (from the zip) or delete the two bundles; the DAW no longer lists the
      plugin after a rescan; `~/Library/Application Support/SHOBEATS/` is still there.
- [ ] Install again: user presets reappear.

## Result

Write here which levels were reached, per DAW and per chip, and every problem with steps to
reproduce. Do not mark a DAW "compatible" for the shop until sections B–E pass in it.
