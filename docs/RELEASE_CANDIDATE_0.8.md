# SHOBEATS FX 0.8 – release candidate report

Branch `claude/dsp-parity-release`. This file records what was fixed and measured for the
release candidate, and what still needs a person (listening, FL Studio, signing, legal text).

## 1. Pitch latency (fixed)

**Problem in 0.8 before this fix:** with Pitch on, the whole output was about 23 ms late, but
the plugin told the host 6 samples. The host could not compensate, the global Dry/Wet mixed a
dry signal 23 ms ahead of the wet one, and switching Pitch on cross-faded an undelayed and a
delayed copy (a doubled note).

**How it works now**

| Situation | Latency reported to the host |
| --- | --- |
| Pitch off (every 0.7 session and preset) | 6 samples, as in 0.7 (the 4× oversampler of the saturation stage, always running) |
| Pitch on | 6 + `PitchShifter::latencyFor(rate)` = 6 + 2 + half the 46 ms grain window |

- The pitch module's delay is now a whole number of samples, and its dry part (Pitch Mix) is
  delayed by exactly that amount.
- The global Dry/Wet dry path and the host-bypass path use the same total delay.
- The reported value follows the Pitch switch. `setLatencySamples()` is only called on the
  message thread: from `prepareToPlay()`, right after a project/preset state is loaded, and from
  a 50 ms timer that notices automation or a click on the switch. The audio thread never calls
  it and takes no lock; it only reads atomics.
- Switching Pitch on or off changes the delay of the whole signal. That switch happens inside
  the existing click-free transition (8 ms fade-out, switch in silence, 40 ms fade-in), the same
  one used for preset loads and chain reordering. The pitch module keeps recording its input
  while it is off, so switching on resumes the delayed signal at once, without a gap.
- Chain reordering does not change the latency (Pitch always sits before the pedal chain).
- Offline rendering: the latency is set in `prepareToPlay()`, so an export that starts with
  Pitch on is compensated from the first sample. Real-time and offline output are identical
  (tested).

**Measured** (`build/tools/cpu_bench/shobeats_cpu_bench --latency`: band-limited noise
through the plugin, delay found by cross-correlation):

| Sample rate | Pitch off: reported / measured | Pitch on: reported / measured | Pitch on (ms) |
| --- | --- | --- | --- |
| 44.1 kHz | 6 / 6 | 1022 / 1022 | 23.2 ms |
| 48 kHz | 6 / 6 | 1112 / 1112 | 23.2 ms |
| 88.2 kHz | 6 / 6 | 2037 / 2037 | 23.1 ms |
| 96 kHz | 6 / 6 | 2216 / 2216 | 23.1 ms |

**Tests** (`tests/LatencyTests.cpp`, 7 test cases): measured = reported at the four rates with
Pitch off, on and off again; nothing arrives before the reported latency and the dry parts of
Pitch Mix and the global Mix arrive on it (0, +7 and −12 st); bypass delay = reported latency;
Pitch toggled during a sine at block sizes 32 / 512 / 2048 with no step above a clean sine's
and the same level after each switch; chain reordering; offline = real time; a saved session
with Pitch on reports its latency before the first block; loading such a state updates the
latency at once.

**What a host does with a latency change** is up to the host. Some re-initialise the plugin
(audio briefly stops, tails are cut); some only apply it when playback stops. This must be
checked by hand in FL Studio (see `FL_STUDIO_TEST_CHECKLIST.md`). Automating the Pitch switch
during playback is therefore not recommended; the switch is meant to be set per project.

### Low-latency pitch mode: evaluated, not added

The latency is half the grain window. Shorter windows were rendered and measured with the same
algorithm (`tools/audio_qa`, folder `12_pitch_window`):

| Window | Latency | Grain rate at +7 st | Energy > 1 semitone from the target: 82 Hz +7 st / 220 Hz +7 st / 220 Hz −12 st / 880 Hz +12 st |
| --- | --- | --- | --- |
| **46 ms (shipped)** | 23 ms | 10.8 Hz | −25 / −31 / −31 / −49 dB |
| 30 ms | 15 ms | 16.6 Hz | −0.6 / −11 / 0 / −41 dB |
| 20 ms | 10 ms | 24.9 Hz | −0.3 / −17 / 0 / −30 dB |
| 12 ms | 6 ms | 41.5 Hz | 0 / 0 / 0 / −12 dB |

With this two-head granular design, any window shorter than 46 ms breaks bass and low-mid notes
(the output collapses onto grain-rate lines more than a semitone away from the note) and turns
the grain modulation from a slow flutter into a buzz. **A usable low-latency mode needs a
different algorithm** (for example pitch-synchronous overlap-add), which is new DSP and was out
of scope for this release candidate. Recommendation: ship 46 ms with correct latency reporting.

## 2. Audio QA renders

`tools/audio_qa` writes 74 WAV files (48 kHz, 24-bit) plus `report.md` and `metrics.csv`:
6 dry signals synthesised by the tool (piano, guitar, synth lead, melody loop, drums, pad; no
third-party samples), 56 renders (each pedal with 0.7 controls and with the 0.8 features, Pitch
at −12 / +7 / +12 st, a Pitch on/off toggle, EQ, Width, four modulation-matrix routings, delay
at 90 % feedback with full drive, Freeze on/off) and the 12 window comparisons above. Renders
are aligned with the dry files (latency removed, as a DAW does).

Screening results (numbers only, **not a sound approval**):

- 0 non-finite samples, no peak above −1.3 dBFS, every feedback tail dies away (delay at 90 %
  feedback + full drive: tail −38 to −50 dB after 2 s), Freeze holds and releases.
- Mono: no render loses more level in mono than in stereo by over 3 dB. Width 180 % loses
  2.3 dB more in mono than the dry pad (expected when widening); Width 0 % is exactly mono.
- One flag: on guitar at 18 dB drive, switching Saturation **Focus** on lowers the level by
  about 3.4 dB against the same setting without Focus (drums: no change). Focus boosts a band
  into the shaper and cuts it after; under heavy drive the cut wins. Listen and decide whether
  Focus needs level compensation.
- Pitch at ±12 st on guitar and drums shows larger sample steps than the dry files (grain
  boundaries on transients). Expected for this algorithm; listen.
- EQ "smile" (+6 / −4 / +6 dB) raises the drums by 5 dB, as the settings ask; the plugin does
  not auto-compensate EQ gain.

## 3. Sound Lab

- The 409 Lab presets (`presets/lab/*.json`) are byte-for-byte unchanged since 0.7 (no diff
  against commit 32a63c5) and render bit-identically in 0.8 (470-render check).
- Loading any built-in or saved preset sets every parameter that the preset does not mention to
  its default (`Preset::applyTo`). An old preset therefore switches Pitch, EQ, Width and every
  modulation slot off, even if the user had them on: old presets always sound as in 0.7.
- Proposal for a separate, optional milestone (not started): see `SOUND_LAB.md`, *Proposal:
  0.8 feature batch*.

## 4. Windows packaging

| Item | Status |
| --- | --- |
| VST3 bundle | Built and validated by CI (`ShobeatsFX.vst3`, x64) |
| Release zip | CI artifact `ShobeatsFX-<version>-Windows-x64-zip`: the bundle + `INSTALL.txt` |
| Installer | `packaging/windows/ShobeatsFX.iss` (Inno Setup 6), CI artifact `ShobeatsFX-<version>-Windows-x64-Setup` |
| User presets kept | Installer never writes to `%APPDATA%\SHOBEATS`. CI installs, reinstalls and uninstalls on the runner and checks that a user preset file survives |
| Upgrade identity | Fixed installer AppId `7012636B-10E8-4C1F-BE69-E0280F6EF44A`; plugin IDs unchanged (manufacturer `Shbt`, plugin `Shfx`, bundle id `com.shobeats.shobeatsfx`) |
| Version metadata | CI checks that the binary's file version equals the CMake project version and prints `moduleinfo.json` |
| Code signing | **Not done: no certificate.** CI signs only when the secrets `WINDOWS_SIGNING_PFX_BASE64` and `WINDOWS_SIGNING_PFX_PASSWORD` exist; otherwise it logs `NOT SIGNED` |
| Licence / EULA text | **Missing.** No licence text exists in the repository; none was written (it is a legal decision) |

**Signing requirements.** An Authenticode code-signing certificate issued to SHOBEATS by a
public certificate authority (OV, or EV for immediate SmartScreen reputation). Since 2023 CAs
issue these keys on hardware tokens or cloud HSMs, so a plain `.pfx` secret may not be
available; the CI step would then be replaced by the provider's signing service (for example
Azure Trusted Signing or the CA's cloud signing tool). Without a signature, Windows SmartScreen
warns on the installer and some users will not install it.

## 5. Release readiness

| Area | State |
| --- | --- |
| Automated tests (Linux, ASan, Windows) | See the final report for the CI run of the release-candidate commit |
| pluginval strictness 10 | Run twice per Windows CI build |
| Latency | Fixed and measured |
| Backward compatibility | 470 / 470 legacy renders bit-identical; 0.7 sessions load intact |
| Sound quality | **Not approved.** Needs listening to the QA renders |
| FL Studio | **Not tested.** Needs the manual checklist |
| Signing | **Blocked** on a certificate |
| Licence text, pricing, activation | **Not defined** (not invented here) |
| macOS / AU / AAX | Not available |
