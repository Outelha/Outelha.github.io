#pragma once

#include "DspCommon.h"

#include <array>

namespace sfx::dsp
{
// Waveshaping saturator with drive, tilt tone control, automatic level
// compensation and a phase-coherent dry/wet mix.
//
// The processor runs this at an oversampled rate; it has no latency itself.
class Saturation
{
public:
    enum class Mode
    {
        soft = 0, // symmetric tanh: smooth, tape-like, odd harmonics
        warm,     // biased tanh: asymmetric, tube-like, adds even harmonics
        hard,     // hard clip: aggressive, bright
        fuzz,     // high-gain asymmetric clip with a gated, sputtery edge
        fold      // sine wavefolder: metallic, synth-like overtones
    };

    static constexpr int numModes = 5;
    static constexpr float minOutputDb = -24.0f, maxOutputDb = 12.0f;
    static constexpr float minDriveDb = 0.0f;
    static constexpr float maxDriveDb = 36.0f;

    struct Parameters
    {
        float driveDb = 12.0f; // input gain into the shaper
        float tone = 0.0f;     // -1 (dark) .. +1 (bright), tilt around 1 kHz
        float outputDb = 0.0f; // post-shaper trim (wet path)
        float mix = 1.0f;      // 0 = dry, 1 = fully saturated
        Mode mode = Mode::soft;
        bool enabled = true;

        // Frequency focus (pre/de-emphasis). The band around focusHz is boosted by up to
        // maxFocusDb before the shaper and cut by exactly the same amount after it, so the
        // clean (small-signal) response stays flat while the distortion concentrates in that
        // band. focus = 0 bypasses the emphasis filters entirely (legacy sound).
        float focusHz = 1000.0f;
        float focus = 0.0f;           // 0..1
        float focusBandwidth = 1.5f;  // octaves
    };

    static constexpr float minFocusHz = 80.0f, maxFocusHz = 8000.0f;
    static constexpr float maxFocusDb = 18.0f;
    static constexpr float minBandwidth = 0.3f, maxBandwidth = 4.0f;

    // Peaking-filter Q for a bandwidth in octaves (RBJ cookbook relation).
    static float bandwidthToQ (float octaves) noexcept;

    // Raw transfer function (no drive, no compensation). Exposed for the UI curve display.
    static float shape (Mode mode, float x) noexcept;

    // Static gain that keeps a -12 dBFS sine at roughly the same peak level for a given drive.
    static float compensationGain (Mode mode, float driveGain) noexcept;

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;
    void setParameters (const Parameters& p) noexcept;

    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // Global Drift slowly wanders the drive (+-1.5 dB); Unstable adds faster flicker (+-1 dB).
    void setMovement (Movement m) noexcept
    {
        drift.setTarget (std::clamp (m.drift, 0.0f, 1.0f));
        instability.setTarget (std::clamp (m.unstable, 0.0f, 1.0f));
    }

private:
    static constexpr int maxChannels = 2;

    struct ChannelState
    {
        DcBlocker dc;
        OnePoleLowpass toneSplit;
        Biquad emphasis, deEmphasis;
    };
    void updateEmphasis() noexcept;
    static constexpr int coefficientInterval = 32;

    std::array<ChannelState, maxChannels> state {};
    double sampleRate = 44100.0;

    Parameters params;
    Mode previousMode = Mode::soft;
    int modeFadeRemaining = 0, modeFadeLength = 1;

    Smoother driveGain, compGain, outGain, mix, lowGain, highGain, drift, instability;
    Smoother focusHz, focusDb, focusQ;
    RandomDrift driveWander, driveFlicker;
    bool firstUpdate = true;
    bool focusWasActive = false;
};
} // namespace sfx::dsp
