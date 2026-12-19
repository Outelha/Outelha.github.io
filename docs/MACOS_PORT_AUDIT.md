# SHOBEATS FX 0.8 – macOS port audit

Branch `claude/macos-0.8-universal`, created from `520e647` (the Windows 0.8 release
candidate on `claude/dsp-parity-release`). The Windows branch is not modified.

## 1. What existed before this branch (audit of `520e647`)

| # | Question | Finding |
| --- | --- | --- |
| 1 | macOS support already present? | **No.** No macOS build, workflow, packaging or documentation. `docs/INSTALL.md` states "there is no macOS, AU or AAX version". |
| 2 | AU and VST3 enabled on macOS? | **No.** `CMakeLists.txt` sets `FORMATS VST3` only (plus optional Standalone). |
| 3 | CMake cross-platform? | **Mostly yes.** Only MSVC-specific flags, all inside `if(MSVC)`. A Linux build already runs in CI (`linux-asan.yml`), so the code compiles with GCC/Clang. No `CMAKE_OSX_*` settings. |
| 4 | macOS CI? | **No.** Workflows: `build-windows.yml`, `linux-asan.yml`. |
| 5 | macOS packaging? | **No.** Only `packaging/windows/` (Inno Setup). |
| 6 | Signing / notarization? | **Windows only, optional:** secrets `WINDOWS_SIGNING_PFX_*`; none configured (the Windows build reports "NOT SIGNED"). Nothing for Apple. Repository secrets cannot be listed from this session, so whether Apple credentials exist is unknown; the new workflow detects them at run time. |
| 7 | Windows-specific C++? | **Only in the test tool** `tools/lifecycle_host/Main.cpp` (`<windows.h>`, `GetModuleHandleW`), already behind `#if JUCE_WINDOWS`. Plugin and DSP code: none. |
| 8 | UI assets / drawing macOS-compatible? | **Yes.** Fonts (Barlow, OFL) and PNG/JPG artwork are embedded with `juce_add_binary_data`; no file paths at run time. Drawing is JUCE `Graphics` (CoreGraphics on macOS); no OpenGL. The editor scales one design-size view with an `AffineTransform`, so Retina rendering is handled by JUCE's backing scale. |
| 9 | Preset storage cross-platform? | **Works but wrong place on macOS.** `PresetManager::defaultUserDirectory()` uses `userApplicationDataDirectory`, which is `%APPDATA%` on Windows but `~/Library` on macOS, so presets would land in `~/Library/SHOBEATS/…` instead of `~/Library/Application Support/…`. Fixed (see 2.3). Factory and Sound Lab presets are compiled into the binary, so they need no files. |
| 10 | 0.8 DSP needs macOS fixes? | **No source change needed.** The DSP is plain C++20 with its own deterministic noise generators (no `std::` random distributions, no `-ffast-math`). Numerical differences between compilers/CPUs are expected and are now measured (section 4). |

## 2. What this branch changes

### 2.1 Build (`CMakeLists.txt`, only inside `if(APPLE)`)

- `CMAKE_OSX_ARCHITECTURES = arm64;x86_64` (one universal binary) and
  `CMAKE_OSX_DEPLOYMENT_TARGET = 11.0` by default; both can be overridden on the command line.
- `FORMATS VST3 AU` on macOS; `AU_MAIN_TYPE kAudioUnitType_Effect`.
- Pinned JUCE is unchanged: `8.0.17-security` (`dabd5ad`). JUCE 8 supports universal builds
  with `CMAKE_OSX_ARCHITECTURES` and the AU v2 wrapper.
- Windows and Linux builds are byte-for-byte the same configuration as before.

**Why macOS 11.0:** it is the first macOS that runs on Apple Silicon, so it is the lowest
target that gives the same minimum for both slices; JUCE 8 supports older targets, but no
older system is tested. This is the *built-for* minimum. The *verified* minimum is only the
macOS version of the CI runners (macOS 15, see the run log); 11–14 are untested.

### 2.2 Plugin identity (unchanged, now also used by the AU)

| Item | Value |
| --- | --- |
| Bundle ID | `com.shobeats.shobeatsfx` |
| Manufacturer code | `Shbt` (shared with SHOBEATS HALFTIME 3D, as intended for one vendor) |
| Plugin code / AU subtype | `Shfx` (HALFTIME 3D uses `H3p1`: no collision) |
| AU type | `aufx` (effect) |
| Vendor / name | `SHOBEATS` / `SHOBEATS FX` |
| Version | 0.8.0 |

Parameter IDs are not changed. JUCE derives AU parameter IDs from the same string IDs the
VST3 uses, and both formats save the same state blob (`getStateInformation`), so a preset or
session state is the same data in VST3 and AU. A project saved with the VST3 cannot be opened
as AU by a DAW (hosts treat formats as different plugins); presets and the state data are
portable.

### 2.3 Preset storage

macOS: `~/Library/Application Support/SHOBEATS/SHOBEATS FX/` with the same sub-folders as
Windows (`Presets/`, `Imported/`, `Approved/`, `curation.json`). The suggested
`…/SHOBEATS/FX/` was not used, so that both systems share one layout and the existing code
path; only the base folder differs (`#if JUCE_MAC` in `PresetManager.cpp`). User presets are
plain JSON, so Windows presets can be copied over unchanged. Nothing is written by the
installer, and uninstalling never touches this folder.

### 2.4 Tests and tools

- `tests/RenderBaselineTests.cpp` (new): every built-in preset (469) at 48 kHz and an
  "everything on + Pitch +7 st" setting at 44.1 / 48 / 88.2 / 96 kHz, compared with
  `tests/fixtures/render_baseline_0.8.json` (rendered by the Linux x86_64 GCC Release build of
  this source). Fails on NaN/Inf, a latency change, or a level/brightness change beyond the
  tolerances below. Runs on Windows, Linux and macOS.
- `tools/lifecycle_host`: can also load the AU (`.component`) on macOS, and has a new
  scenario H that checks the latency **as the host sees it through the plugin format**
  (VST3 `restartComponent`, AU latency property) against the delay measured by
  cross-correlation, at 4 sample rates with Pitch off and on.
- `tools/compare_renders.py` (new): compares the arm64 and x86_64 renders of every preset.

### 2.5 CI (`.github/workflows/build-macos.yml`) and packaging (`packaging/macos/`)

See the workflow file; summary in `docs/MACOS_TEST_CHECKLIST.md` and the final report.

## 3. Lifecycle and thread safety on macOS

The FL Studio crash class fixed for Windows (editor/timer/processor lifetime when deleting the
plugin) is platform-independent JUCE code; the same fixes apply. On macOS it is exercised by:
the lifecycle host scenarios A–G on **both** VST3 and AU, on **both** arm64 and Intel runners;
pluginval strictness 10 (editor open/close, state, threads); the ASan job (arm64). Latency is
still only reported from the message thread (timer / `prepareToPlay` / state load), which is
what the JUCE AU wrapper expects: it posts `kAudioUnitProperty_Latency` changes on the
message thread.

## 4. Numerical behaviour across compilers and CPUs

### Root cause found: fused multiply-add on arm64 (fixed)

The first Apple Silicon CI run differed from the Windows-equivalent reference more than
expected: worst window level 0.34 dB, brightness up to 2.6 dB on 4 Sound Lab presets (all with
the Resampler on), and saved plugin states differing in the last digits (`eqHighGain` 0.0
saved as -3.35e-7, `mod1Amount` 0.0 as 4.7e-8, …). The Intel Mac run matched the reference
to 0.0006 dB.

Investigation:
1. A local Linux Clang build with FMA forced on (`-mfma -ffp-contract=fast`) reproduced the
   arm64 numbers **exactly** (0.3390 / 2.6262 / 0.6742 dB), so the cause is code generation,
   not macOS.
2. Bisecting the "Echoed Arpeggio" preset: −28 dB difference with the Resampler on, −106 dB
   with only the Resampler off. Its sample clock (`phase >= 1.0f`) and quantiser
   (`std::round`) are hard decisions that turn last-bit rounding differences into a different
   grain pattern.
3. The same Clang build with `-mfma -ffp-contract=off` is **bit-identical** to the GCC
   reference: 470 of 470 renders and 470 of 470 saved states.

**Root cause:** Apple Clang contracts `a*b + c` into one fused multiply-add on arm64 by
default; MSVC (Windows x64, the shipped build) and GCC in ISO C++ mode do not. FMA rounds once
instead of twice, which changes results in the last bit, also inside JUCE's parameter range
conversions (hence the state digits).

**Fix:** `-ffp-contract=off` for all macOS code (`CMakeLists.txt`, `if(APPLE)` only). The
Windows build is unchanged. Cost: arm64 loses FMA fusion in DSP loops; CPU use is checked by
the CI's `cpu_bench`.

### Remaining expected differences and tolerances

Apple's `libm` (`sinf`, `expf`, …) is not guaranteed to round every value exactly like
Microsoft's or glibc's, so bit-identical output across Windows and macOS is not claimed. The
render-baseline test therefore compares fingerprints, not samples:

| Measure | Tolerance | Reason |
| --- | --- | --- |
| RMS of each 0.5 s window, per channel | ±0.75 dB | below a clearly audible level change (~1 dB), far smaller than any broken effect or wrong gain |
| RMS of the first difference (brightness) | ±0.75 dB | catches tone/filter changes |
| Brightness, presets with the Resampler on | ±4 dB | hard sample/hold and quantiser decisions amplify any last-bit difference (see above) |
| Peak | ±1.5 dB | peaks of feedback/random effects move more than RMS |
| Windows below −70 dBFS in both | ignored | silence vs. near-silence |
| Latency | exact | |
| NaN / Inf | none allowed | |
| Saved plugin state, arm64 vs x86_64 Mac | byte-identical | `tools/compare_renders.py`, job *Compare arm64 and x86_64 renders* |

Every CI run prints its measured deviations (`render baseline: …`) and attaches the arm64 vs
x86_64 sample comparison (`macos-arch-compare`, also in the run summary).
