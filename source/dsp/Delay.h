#pragma once

#include "DspCommon.h"

#include <array>

namespace sfx::dsp
{
// Stereo delay with tempo sync, filtered and gently saturated feedback,
// ping-pong mode and stereo width.
class Delay
{
public:
    // Echo character. Digital is the original SHOBEATS delay.
    enum class Mode
    {
        digital = 0, // clean repeats, filters only
        tape,        // asymmetric saturation, darker repeats, slow wow on the repeats
        analog       // bucket-brigade style: dark, soft-clipped, a little clock noise
    };
    static constexpr int numModes = 3;

    static constexpr float minTimeMs = 1.0f, maxTimeMs = 2000.0f;
    static constexpr float maxFeedback = 0.95f;

    struct Parameters
    {
        float timeMs = 375.0f;
        bool sync = true;
        int division = 7; // 1/8
        float feedback = 0.4f;
        float lowCutHz = 120.0f;
        float highCutHz = 8000.0f;
        bool pingPong = false;
        float width = 1.0f;
        float mix = 0.3f;
        bool enabled = true;

        // Added in 0.8. Defaults reproduce the earlier sound exactly.
        Mode mode = Mode::digital;
        float drive = 0.0f;       // 0..1: saturation inside the feedback loop (0 = the gentle legacy limiter)
        float modDepth = 0.0f;    // 0..1: delay-time modulation (chorused / tape-wobble repeats)
        float modRateHz = 0.5f;
        bool freeze = false;      // hold the current repeats: input muted, loop gain 1, no filtering
    };

    static constexpr float maxModMs = 4.0f;
    static constexpr float minModRateHz = 0.05f, maxModRateHz = 8.0f;

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;
    void setParameters (const Parameters& p, double bpm) noexcept;
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // Global Drift slowly wanders the delay time; Unstable adds wobble and jitter.
    void setMovement (Movement m) noexcept
    {
        drift.setTarget (std::clamp (m.drift, 0.0f, 1.0f));
        instability.setTarget (std::clamp (m.unstable, 0.0f, 1.0f));
    }

private:
    static constexpr int coefficientInterval = 32;

    double sampleRate = 44100.0;
    bool firstUpdate = true;
    bool isIdle = false;
    bool pingPong = false;

    std::array<DelayLine, 2> lines;
    std::array<Svf, 2> lowCut, highCut;
    RandomDrift wobble, wander, jitter;
    Smoother time, feedback, lowCutHz, highCutHz, width, mix, drift, instability;
    Smoother drive, modDepth, modRate, freezeAmount, character;
    Mode mode = Mode::digital, previousMode = Mode::digital;
    std::array<OnePoleLowpass, 2> colour; // extra per-repeat darkening of the tape / analog modes
    Noise clockNoise { 0xbbd0c1u };
    float modPhase = 0.0f;
};
} // namespace sfx::dsp
