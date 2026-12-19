#pragma once

#include <cmath>

#include "DspCommon.h"

#include <array>

// Global utility processors (added in 0.8). They sit outside the reorderable pedal chain:
//   input -> Pitch -> [8-pedal chain] -> EQ -> Width -> global mix / output
// so existing chain orders, presets and sessions keep their meaning. Every module is off by
// default and, while off, leaves the audio untouched (bit-exact).
namespace sfx::dsp
{
//==============================================================================
// Time-domain granular pitch shifter: two read heads sweep a short delay line with
// crossfading Hann windows (sum = 1). Low CPU, no FFT, works on any material, with the
// usual "granular" character on large shifts (a slight chorus/warble, no formant
// preservation). The wet signal runs about half a window (~23 ms) behind the input, and the
// dry path inside the module is delayed by the same amount so the Mix control does not comb-
// filter. This internal delay is not reported to the host as latency (it would change the
// plugin's latency whenever the module is switched); see docs/FEATURE_AUDIT.md.
class PitchShifter
{
public:
    static constexpr float minSemitones = -24.0f, maxSemitones = 24.0f;
    static constexpr float maxFineCents = 100.0f;
    static constexpr float windowMs = 46.0f;

    struct Parameters
    {
        bool enabled = false;
        float semitones = 0.0f;
        float fineCents = 0.0f;
        float mix = 1.0f;
    };

    // grainMs is the length of one grain window; the default is the shipped 46 ms.
    // Other values are only used by the latency/quality evaluation tool.
    void prepare (double sampleRate, int numChannels, float grainMs = windowMs);
    // Clears the input history too (host reset). restart() keeps it: the module always records
    // its input, so switching it on resumes the delayed signal at once instead of after a gap.
    void reset() noexcept;
    void restart() noexcept;
    void setParameters (const Parameters& p) noexcept;
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    float getWindowSamples() const noexcept { return window; }
    bool isActive() const noexcept { return active; }

    // Exact delay of the module while it is enabled (dry and wet are aligned to it);
    // 0 while disabled. The plugin reports it to the host.
    int getLatencySamples() const noexcept { return latency; }
    static int latencyFor (double sampleRate, float grainMs = windowMs) noexcept
    {
        return 2 + static_cast<int> (std::lround (0.5 * grainMs * 0.001 * sampleRate));
    }

private:
    static constexpr int maxChannels = 2;
    double sampleRate = 44100.0;
    float window = 2048.0f;
    int latency = 1026;
    float phase = 0.0f;
    bool active = false, firstUpdate = true;
    std::array<DelayLine, maxChannels> lines;
    Smoother ratio, mix;
};

//==============================================================================
// Three-band equaliser: low shelf, fully parametric mid peak, high shelf (RBJ biquads).
// The UI can draw the real response with magnitudeDb().
class Equalizer
{
public:
    static constexpr float maxGainDb = 15.0f;
    static constexpr float minLowHz = 30.0f, maxLowHz = 500.0f;
    static constexpr float minMidHz = 150.0f, maxMidHz = 8000.0f;
    static constexpr float minHighHz = 1500.0f, maxHighHz = 16000.0f;
    static constexpr float minQ = 0.3f, maxQ = 6.0f;

    struct Parameters
    {
        bool enabled = false;
        float lowHz = 120.0f, lowGainDb = 0.0f;
        float midHz = 1000.0f, midGainDb = 0.0f, midQ = 0.9f;
        float highHz = 6000.0f, highGainDb = 0.0f;
    };

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;
    void setParameters (const Parameters& p) noexcept;
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // Combined response (dB) of the three bands for the given settings. Real-time safe.
    static float magnitudeDb (const Parameters& p, float hz, double sampleRate) noexcept;

private:
    static constexpr int maxChannels = 2;
    static constexpr int coefficientInterval = 32;
    void updateCoefficients() noexcept;

    double sampleRate = 44100.0;
    bool firstUpdate = true, wasActive = false;
    std::array<std::array<Biquad, 3>, maxChannels> bands;
    Smoother lowHz, lowGain, midHz, midGain, midQ, highHz, highGain, wet;
};

//==============================================================================
// Mid/side stereo width with optional mono bass.
//  width 0 = mono, 1 = unchanged, 2 = side doubled. Only the side signal is scaled, so the
//  mono fold-down (L+R) never contains anything new: widening cannot cancel in mono.
//  Above width 1 both channels are trimmed (at most -2.8 dB at width 2) so a fully
//  decorrelated signal gains no more than about +1.2 dB.
//  monoBassHz > 0 removes the side signal below that frequency (tight, mono-safe low end).
class StereoWidth
{
public:
    static constexpr float maxWidth = 2.0f;
    static constexpr float maxMonoBassHz = 500.0f;

    struct Parameters
    {
        bool enabled = false;
        float width = 1.0f;
        float monoBassHz = 0.0f;
    };

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;
    void setParameters (const Parameters& p) noexcept;
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

private:
    double sampleRate = 44100.0;
    bool firstUpdate = true, monoBassOn = false;
    Smoother width, enabledGain, bassHz;
    Svf sideSplit;
};

//==============================================================================
// Correlation and balance read-out for a stereo signal (+1 = mono, 0 = unrelated,
// -1 = out of phase). Accumulated on the audio thread, read by the UI.
struct StereoAnalysis
{
    static float correlation (const float* left, const float* right, int numSamples) noexcept
    {
        double lr = 0.0, ll = 0.0, rr = 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            lr += static_cast<double> (left[i]) * right[i];
            ll += static_cast<double> (left[i]) * left[i];
            rr += static_cast<double> (right[i]) * right[i];
        }
        const auto den = std::sqrt (ll * rr);
        return den > 1.0e-12 ? static_cast<float> (lr / den) : 1.0f;
    }
};
} // namespace sfx::dsp
