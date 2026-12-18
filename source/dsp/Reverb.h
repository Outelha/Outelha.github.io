#pragma once

#include "DspCommon.h"

#include <array>

namespace sfx::dsp
{
// Algorithmic stereo reverb: pre-delay -> input allpass diffusion -> 8-line
// feedback delay network (Householder mixing, per-line damping and gentle
// delay modulation) -> width control.
class Reverb
{
public:
    // Reverb characters. All use the same 8-line network with different line scaling,
    // diffusion and early reflections.
    enum class Mode
    {
        classic = 0, // the original SHOBEATS reverb: smooth, diffuse, hall-like
        room,        // shorter lines plus discrete early reflections: close, wooden
        plate        // dense, bright, fast build-up without early reflections
    };
    static constexpr int numModes = 3;

    static constexpr float minDecaySeconds = 0.2f, maxDecaySeconds = 20.0f;
    static constexpr float maxPredelayMs = 250.0f;

    struct Parameters
    {
        float size = 0.6f;          // 0..1, scales the delay network
        float decaySeconds = 2.5f;  // RT60
        float damping = 0.4f;       // 0 = bright, 1 = dark
        float predelayMs = 20.0f;
        float width = 1.0f;         // 0 = mono, 1 = full stereo
        float mix = 0.3f;
        bool enabled = true;

        // Added in 0.8. Defaults reproduce the earlier sound exactly.
        Mode mode = Mode::classic;
        float lowDamping = 0.0f;  // 0..1: shortens the decay below ~250 Hz (clearer, less boomy tails)
        float modulation = 0.25f; // 0..1: delay-line modulation depth; 0.25 = the original depth
    };

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;
    void setParameters (const Parameters& p) noexcept;

    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // Global Drift deepens the delay-line modulation (lusher, chorused tail);
    // Unstable speeds it up (more irregular shimmer).
    void setMovement (Movement m) noexcept
    {
        modDepthScale.setTarget (1.0f + 3.0f * std::clamp (m.drift, 0.0f, 1.0f));
        modRateScale.setTarget (1.0f + 3.0f * std::clamp (m.unstable, 0.0f, 1.0f));
    }

    static constexpr int numLines = 8;

private:
    static constexpr int numDiffusers = 4;
    static constexpr float minSizeScale = 0.35f, maxSizeScale = 1.6f;

    struct Allpass
    {
        DelayLine line;
        std::size_t length = 1;
        float g = 0.6f;
        float process (float x) noexcept
        {
            const auto delayed = line.readInteger (length - 1);
            const auto v = x + g * delayed;
            line.push (v);
            return delayed - g * v;
        }
    };

    void updateLoopGains() noexcept;
    float sizeToScale (float size) const noexcept;

    double sampleRate = 44100.0;
    bool firstUpdate = true;
    bool isIdle = false;
    Parameters params;

    std::array<DelayLine, 2> predelay;
    std::array<std::array<Allpass, numDiffusers>, 2> diffusers;

    std::array<DelayLine, numLines> lines;
    std::array<OnePoleLowpass, numLines> damping;
    std::array<float, numLines> lineGain {};
    std::array<float, numLines> lowGainRatio {};
    std::array<OnePoleLowpass, numLines> lowSplit;
    float lowDampingAmount = 0.0f;
    Mode mode = Mode::classic;
    Smoother erLevel, modAmount;
    std::array<float, numLines> modPhase {};
    std::array<Smoother, numLines> lineLength;

    Smoother predelaySamples, mix, width, modDepthScale, modRateScale;
};
} // namespace sfx::dsp
