# SHOBEATS FX 0.8 – feature audit

Branch `claude/dsp-parity-release`, based on `claude/hardware-ui-redesign` (32a63c5, the 0.7
UI redesign + Sound Lab). Status words:

- **COMPLETE AND TESTED** – DSP, parameter, UI control and automated tests exist and pass.
  "Tested" means the automated suite (Linux, and Windows CI where noted). No feature has been
  tested in FL Studio or any other DAW (see *Not tested*).
- **IMPLEMENTED BUT UNVERIFIED** – works and is covered for safety (no NaN, bounded), but the
  *sound quality* has not been judged in listening tests.
- **PARTIALLY IMPLEMENTED** – part of the request exists; the gap is stated.
- **MISSING** – not implemented.
- **BLOCKED** – cannot be done from this environment.

## 1. Preserved 0.7 work (unchanged behaviour)

| Feature | Status | Evidence |
| --- | --- | --- |
| Plugin identity (name ShobeatsFX, codes `Shbt` / `Shfx`, VST3) | COMPLETE AND TESTED | `CMakeLists.txt`; only the version changed (0.7.0 → 0.8.0) |
| The 61 parameter IDs of 0.7, their ranges and defaults | COMPLETE AND TESTED | `source/Parameters.cpp` (new IDs appended only); `CompatibilityTests.cpp` |
| State format (`ShobeatsFXState` XML, chain order attribute) | COMPLETE AND TESTED | unchanged; 0.7 state fixtures load (`tests/fixtures/state_0_7`) |
| FL Studio removal-crash fix (`prepared` flag) | COMPLETE AND TESTED (Linux host simulation only) | `PluginProcessor.cpp` untouched there; `LifecycleTests.cpp`, `tools/lifecycle_host` in CI |
| UI redesign (hardware look, DELAY skin, Main/Advanced views) | COMPLETE AND TESTED | no file of the redesign rewritten; only controls added (`DetailPanel.cpp`) and one new panel. DELAY skin tests updated for the 3 new delay knobs |
| 60 factory presets, 409 Sound Lab presets | COMPLETE AND TESTED | **all 469 + the default state render bit-identically** in 0.7 and 0.8 (see §5) |
| Sound Lab generator | PARTIALLY IMPLEMENTED | unchanged and working; it does **not** use the 0.8 parameters yet (would need a new `generatorVersion`) |

## 2. P1 – new DSP in existing pedals

| Feature | Status | Source | Tests |
| --- | --- | --- | --- |
| Reverse feedback (0–90 %, soft-limited, each repeat reversed again) | COMPLETE AND TESTED | `dsp/Reverse.cpp` | `ParityTests.cpp`: bounded at max feedback 10 s, decays to silence |
| Reverse low cut / high cut on the wet signal | COMPLETE AND TESTED | `dsp/Reverse.cpp` | `ParityTests.cpp`: out-of-band energy removed |
| Delay feedback saturation (**Drive**) | COMPLETE AND TESTED | `dsp/Delay.cpp` (pre-gain g, post-gain 1/g around tanh; drive 0 = the 0.7 limiter exactly) | bounded at 0.9 feedback + full drive, all characters |
| Delay character Digital / Tape / Analog | IMPLEMENTED BUT UNVERIFIED | `dsp/Delay.cpp` (colour filter, even-harmonic bend + wow, or clock noise; crossfaded) | stability only |
| Delay time modulation (Mod, Mod Rate) | COMPLETE AND TESTED | `dsp/Delay.cpp` | stability; covered by the 0.9-feedback test |
| Delay Freeze | COMPLETE AND TESTED | `dsp/Delay.cpp` (unity loop of unfiltered repeats, input muted, movement stopped) | `ParityTests.cpp`: 8 s frozen, no growth, input excluded |
| Saturation frequency focus (Focus Hz, Focus, Width) | COMPLETE AND TESTED | `dsp/Saturation.cpp` (+G / −G peaking pair around the shaper, exact inverses) | flat small-signal response; 3rd harmonic ×2+ in the focused band |

## 3. P2 – modulation

| Feature | Status | Source | Tests |
| --- | --- | --- | --- |
| 2 LFOs: sine, triangle, square, saw up/down, random step, smooth random | COMPLETE AND TESTED | `dsp/Modulation.cpp` | deterministic, in range, unipolar 0..1 |
| LFO rate 0.01–20 Hz, tempo sync (divisions 1/1 … 1/32 incl. dotted / triplet), phase, uni/bipolar, retrigger on transport start | COMPLETE AND TESTED | `dsp/Modulation.cpp` | phase follows the host song position exactly |
| Envelope follower (attack, release, sensitivity) | COMPLETE AND TESTED | `dsp/Modulation.cpp` | rises / falls test |
| 2 macros | COMPLETE AND TESTED | `Parameters.cpp`, `ModulationEngine.cpp` | used as sources in the stress test |
| 8-slot matrix, per-slot amount −100…+100 %, 39 destinations | COMPLETE AND TESTED | `ModulationEngine.cpp` | moves the sound, never the stored value; every source on every slot at block sizes 1…4096 stays finite |
| Real-time safety | COMPLETE AND TESTED | no locks or allocation on the audio thread; control rate 32 samples; zero cost while no slot is active | stress test; Linux ASan CI |
| UI API | COMPLETE | `getSourceValue()`, `getSlotOffset()` (lock-free); used by the Global page lights | UI binding test |
| LFO rate as a destination (LFO modulating an LFO) | MISSING | – | – |

The matrix adds to the destination's **normalised** value (the host's 0..1 view), clamps it and
converts back, so destinations keep their skew and never leave their range. Automation and presets
keep the un-modulated base values.

## 4. P3 / P4 – new modules and extensions

| Feature | Status | Source | Notes |
| --- | --- | --- | --- |
| Pitch shifter ±24 st, ±100 ct, mix (before the chain) | IMPLEMENTED BUT UNVERIFIED | `dsp/Utility.cpp` | two-head granular, 46 ms window. +12 st measured within 2 % of the target. **Not transparent** (grain artefacts on sustained tones). Its delay (1022–2216 samples, about 23 ms) is reported to the host while Pitch is on; measured = reported at 44.1/48/88.2/96 kHz (`LatencyTests.cpp`, `RELEASE_CANDIDATE_0.8.md`) |
| 3-band EQ (low shelf, parametric mid, high shelf, ±15 dB), after the chain | COMPLETE AND TESTED | `dsp/Utility.cpp` | measured response = `Equalizer::magnitudeDb()` within 0.5 dB; the Global page draws that curve |
| Stereo width 0–200 % with mono bass 20–500 Hz | COMPLETE AND TESTED | `dsp/Utility.cpp` | mono fold-down unchanged up to 100 %, never boosted above; mono bass is a 12 dB/oct high-pass on the side signal (the first version only reached −9 dB; caught by the test and fixed) |
| Output correlation meter | COMPLETE AND TESTED | `PluginProcessor.cpp` (≈300 ms smoothing), `ui/GlobalPanel.cpp` | |
| Macros | COMPLETE AND TESTED | see §3 | |
| Tape: wow rate, flutter rate, scrape flutter, flux, low cut | IMPLEMENTED BUT UNVERIFIED | `dsp/Tape.cpp` | bounded at extremes; sound not listening-tested |
| Chorus: triangle waveform, analog (BBD-style) drive | IMPLEMENTED BUT UNVERIFIED | `dsp/Chorus.cpp` | bounded at extremes |
| Reverb: Classic / Room (early reflections) / Plate characters, low damping, modulation depth | IMPLEMENTED BUT UNVERIFIED | `dsp/Reverb.cpp` | every character decays to silence; low damping proven gain ≤ 1 |
| Resampler: drive, anti-alias pre-filter | IMPLEMENTED BUT UNVERIFIED | `dsp/Resampler.cpp` | |
| Chorus "clock", Reverb early/late blend, Reverb saturation, Reverse alternative type, internal mixer | MISSING | – | the remaining reasons for partial conversions (§6) |

## 5. Backward compatibility (P0)

- **Rule:** new parameters are appended; every default reproduces the 0.7 signal path. A 0.7
  session has no value for them, so APVTS gives them their defaults when it loads.
- **Proof 1 – audio:** `tools/compat_render` renders the default state and all 469 built-in
  presets (4 s chord + clicks, 48 kHz) through a fresh processor. Built from 0.7 (32a63c5) and
  from 0.8, **470 / 470 outputs are bit-identical** (max difference 0.0). The comparison first
  found two regressions, both fixed before commit:
  - Tape: the larger delay buffer (for Scrape) moved the point where extreme wow + Drift is
    clamped (−8.5 dB difference on "Tape Stop Dreams"). The 0.7 clamp is now kept exactly.
  - Chorus: wrapping the LFO phase changed the sine by rounding (≈ −62 dB). The sine now uses
    the unwrapped phase as before.
- **Proof 2 – sessions:** `tests/fixtures/state_0_7/*.state` are real state blobs written by
  the 0.7 build. `CompatibilityTests.cpp` loads each into 0.8 and checks every one of the 61
  stored values and that all 81 new parameters are at their defaults (even when they were
  changed before loading), that no modulation is active, and that save → reload renders
  identically.
- **Not tested:** loading a real FL Studio project saved with 0.7 in FL Studio. The state
  blob FL Studio stores is the same `getStateInformation` data, so the fixtures cover the
  format, but no FL Studio session was opened.

## 6. Preset converter (P5)

See `docs/IMPORT.md` for the mapping table. On the user's private archive (652 files,
analysed locally, never committed or bundled):

| | Converted | Partial | Failed |
| --- | --- | --- | --- |
| 0.7 converter | 25 | 627 | 0 |
| 0.8 converter | 319 | 333 | 0 |

"Converted" still means *approximated*, not identical; several new mappings rely on unpublished
source curves and are reported as such in every preset's notes.

## 7. Audio safety and CPU (P6)

- No NaN / Inf and bounded output for every new module at 44.1, 48, 88.2 and 96 kHz
  (`ParityTests.cpp`), at block sizes 1–4096 with all modulation active (`CompatibilityTests.cpp`),
  and across the 652 converted presets (0 non-finite, loudest peak −2.1 dBFS on the test signal).
- Denormal / non-finite guards (`sanitise`) on every new feedback path.
- Latency reported: 6 samples (the 4× oversampled saturation, unchanged from 0.7), plus the Pitch delay while Pitch is on.
- CPU, measured with `tools/cpu_bench` (10 s, 512-sample blocks, median of 3, one instance,
  one core of an Intel Xeon @ 2.10 GHz cloud VM, Linux Release build). Measurements on this
  machine only; a user's computer will differ:

| Configuration | 44.1 kHz | 48 kHz | 88.2 kHz | 96 kHz |
| --- | --- | --- | --- | --- |
| all modules off | 0.39 % | 0.43 % | 0.78 % | 0.77 % |
| 8 pedals on | 3.48 % | 3.75 % | 5.36 % | 7.53 % |
| 8 pedals + Pitch / EQ / Width | 4.87 % | 5.15 % | 7.48 % | 10.44 % |
| all on + 8 modulation slots | 5.11 % | 5.55 % | 9.67 % | 10.28 % |

## 8. Not tested / blocked

| Item | Status | Why |
| --- | --- | --- |
| FL Studio (load, automation, project reload, removal) | BLOCKED | needs FL Studio on Windows; not available here. The lifecycle host and pluginval are the closest automated checks |
| macOS, AU, AAX builds | MISSING | no macOS CI or signing setup in the repository; AAX also needs the Avid SDK and a PACE account |
| Listening tests of the new characters and the pitch shifter | MISSING | needs human listening |
| Code signing / installer | MISSING | out of scope of this branch |

## 9. Known issues

1. ~~Pitch module latency is not reported.~~ **Fixed in the release candidate:** the latency is
   reported and follows the Pitch switch; dry/wet, bypass and offline rendering are aligned.
   How FL Studio reacts to a latency change during playback is still to be checked by hand.
   A shorter, lower-latency window was measured and rejected (see `RELEASE_CANDIDATE_0.8.md`).
2. Delay character, Tape scrape/flux, Chorus analog, Reverb characters and the pitch shifter
   have not been judged by ear.
3. The Sound Lab does not yet generate presets with the 0.8 features.
