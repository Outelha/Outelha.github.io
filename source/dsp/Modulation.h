#pragma once

#include "DspCommon.h"

#include <array>

// Modulation sources for the SHOBEATS modulation matrix (added in 0.8).
//
// Pure DSP, no JUCE: two LFOs, an envelope follower and two macro knobs. The processor
// evaluates them at control rate (every 32 samples while any slot is active) and adds
// "amount x source" to each slot's destination parameter in the parameter's normalised
// 0..1 range, so every destination stays inside its legal range and keeps the parameter's
// own skew (e.g. frequencies move musically, on a log-like scale).
//
// The smoothing inside each effect (20-120 ms one-pole smoothers) removes the control-rate
// steps, so modulated parameters change without zipper noise.
namespace sfx::dsp
{
class Lfo
{
public:
    enum class Shape
    {
        sine = 0,
        triangle,
        square,
        sawUp,
        sawDown,
        randomStep,  // sample & hold: a new random value every cycle
        randomSmooth // smoothed random: glides between random values
    };
    static constexpr int numShapes = 7;
    static constexpr float minRateHz = 0.01f, maxRateHz = 20.0f;

    struct Parameters
    {
        Shape shape = Shape::sine;
        float rateHz = 1.0f;
        bool sync = false;
        int division = 4;      // index into divisionBeats when synced
        float phaseOffset = 0; // 0..1 of a cycle
        bool unipolar = false; // false: -1..+1, true: 0..1
        bool retrigger = false;// restart the cycle when the host transport starts
    };

    explicit Lfo (unsigned seed = 0x1f0u) noexcept : noise (seed), seedValue (seed) {}

    void reset() noexcept;
    void setParameters (const Parameters& p) noexcept { params = p; }

    // Advances by 'seconds'. When synced and the host provides a playing transport, the
    // phase is derived from the song position (ppq) so the LFO lands on the beat and an
    // offline render is identical every time.
    float advance (double seconds, double bpm, bool hostPlaying, double ppqPosition, bool hasPpq) noexcept;

    float getValue() const noexcept { return value; }
    float getPhase() const noexcept { return phase; }

    static float shapeValue (Shape s, float phase) noexcept; // bipolar, deterministic shapes only

private:
    Parameters params;
    Noise noise;
    unsigned seedValue;
    float phase = 0.0f, value = 0.0f;
    float randomCurrent = 0.0f, randomPrevious = 0.0f;
    bool wasPlaying = false;
    void newRandom() noexcept;
};

// Peak envelope follower with separate attack and release, output 0..1.
class EnvelopeFollower
{
public:
    struct Parameters
    {
        float attackMs = 10.0f;
        float releaseMs = 250.0f;
        float gainDb = 0.0f; // input sensitivity
    };
    static constexpr float minAttackMs = 0.5f, maxAttackMs = 200.0f;
    static constexpr float minReleaseMs = 10.0f, maxReleaseMs = 3000.0f;
    static constexpr float maxGainDb = 24.0f;

    void prepare (double sampleRate) noexcept { sr = sampleRate; reset(); }
    void reset() noexcept { env = 0.0f; }
    void setParameters (const Parameters& p) noexcept;

    // Feeds one block of the input (max of the channels); updates the envelope.
    void process (const float* const* channels, int numChannels, int numSamples) noexcept;
    float getValue() const noexcept { return std::clamp (env, 0.0f, 1.0f); }

private:
    double sr = 44100.0;
    float attack = 0.0f, release = 0.0f, gain = 1.0f;
    float env = 0.0f;
};
} // namespace sfx::dsp
