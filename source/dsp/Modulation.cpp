#include "Modulation.h"

namespace sfx::dsp
{
float Lfo::shapeValue (Shape s, float p) noexcept
{
    p -= std::floor (p);
    switch (s)
    {
        case Shape::sine: return std::sin (twoPi * p);
        case Shape::triangle: return p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
        // Square with slightly rounded edges (about 1 % of the cycle) to avoid clicks.
        case Shape::square: return std::tanh (60.0f * std::sin (twoPi * p));
        case Shape::sawUp: return 2.0f * p - 1.0f;
        case Shape::sawDown: return 1.0f - 2.0f * p;
        case Shape::randomStep:
        case Shape::randomSmooth: return 0.0f;
    }
    return 0.0f;
}

void Lfo::reset() noexcept
{
    noise.seed (seedValue);
    phase = 0.0f;
    value = 0.0f;
    randomPrevious = 0.0f;
    randomCurrent = noise.nextBipolar();
    wasPlaying = false;
}

void Lfo::newRandom() noexcept
{
    randomPrevious = randomCurrent;
    randomCurrent = noise.nextBipolar();
}

float Lfo::advance (double seconds, double bpm, bool hostPlaying, double ppq, bool hasPpq) noexcept
{
    const auto previousPhase = phase;
    if (params.sync)
    {
        const auto beats = static_cast<double> (divisionBeats[static_cast<std::size_t> (std::clamp (params.division, 0, numDivisions - 1))]);
        if (hostPlaying && hasPpq)
            phase = static_cast<float> (ppq / beats - std::floor (ppq / beats)); // locked to the song position
        else
            phase += static_cast<float> (seconds * std::max (20.0, bpm) / 60.0 / beats);
    }
    else
    {
        if (params.retrigger && hostPlaying && ! wasPlaying)
            phase = 0.0f;
        phase += static_cast<float> (seconds) * std::clamp (params.rateHz, minRateHz, maxRateHz);
    }
    wasPlaying = hostPlaying;

    bool wrapped = phase >= 1.0f || phase < previousPhase;
    phase -= std::floor (phase);
    if (wrapped)
        newRandom();

    const auto p = phase + params.phaseOffset;
    float v;
    switch (params.shape)
    {
        case Shape::randomStep: v = randomCurrent; break;
        case Shape::randomSmooth:
        {
            // Raised-cosine glide from the previous random value to the current one.
            const auto t = 0.5f - 0.5f * std::cos (pi * phase);
            v = randomPrevious + t * (randomCurrent - randomPrevious);
            break;
        }
        default: v = shapeValue (params.shape, p); break;
    }
    value = params.unipolar ? 0.5f + 0.5f * v : v;
    return value;
}

void EnvelopeFollower::setParameters (const Parameters& p) noexcept
{
    auto coeff = [this] (float ms) { return static_cast<float> (std::exp (-1.0 / std::max (1.0, sr * ms * 0.001))); };
    attack = coeff (std::clamp (p.attackMs, minAttackMs, maxAttackMs));
    release = coeff (std::clamp (p.releaseMs, minReleaseMs, maxReleaseMs));
    gain = dbToGain (std::clamp (p.gainDb, 0.0f, maxGainDb));
}

void EnvelopeFollower::process (const float* const* channels, int numChannels, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
    {
        float x = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            x = std::max (x, std::abs (channels[ch][i]));
        x *= gain;
        const auto c = x > env ? attack : release;
        env = x + c * (env - x);
    }
    env = sanitise (env);
}
} // namespace sfx::dsp
