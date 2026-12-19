#include "Utility.h"

namespace sfx::dsp
{
//==============================================================================
void PitchShifter::prepare (double newSampleRate, int, float grainMs)
{
    sampleRate = newSampleRate;
    // An even window keeps the half-window delay, and so the latency, a whole number of samples.
    latency = latencyFor (sampleRate, grainMs);
    window = 2.0f * static_cast<float> (latency - 2);
    for (auto& l : lines)
        l.prepare (static_cast<std::size_t> (window) + 8);
    ratio.prepare (sampleRate, 30.0f);
    mix.prepare (sampleRate, 20.0f);
    firstUpdate = true;
    active = false;
    reset();
}

void PitchShifter::reset() noexcept
{
    for (auto& l : lines)
        l.reset();
    restart();
}

void PitchShifter::restart() noexcept
{
    phase = 0.0f;
    for (auto* s : { &ratio, &mix })
        s->snapToTarget();
}

void PitchShifter::setParameters (const Parameters& p) noexcept
{
    const auto st = std::clamp (p.semitones, minSemitones, maxSemitones) + std::clamp (p.fineCents, -maxFineCents, maxFineCents) * 0.01f;
    ratio.setTarget (std::pow (2.0f, st / 12.0f));
    mix.setTarget (std::clamp (p.mix, 0.0f, 1.0f));
    if (firstUpdate)
    {
        for (auto* s : { &ratio, &mix })
            s->snapToTarget();
        firstUpdate = false;
    }
    // Switching on or off changes the module's delay, so it is a hard switch with clean
    // buffers. The plugin only switches while its output is faded to silence.
    if (p.enabled != active)
    {
        active = p.enabled;
        restart();
    }
}

void PitchShifter::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = std::min (numChannels, maxChannels);
    if (! active)
    {
        // Keep recording (output untouched) so a later switch-on has no silent gap.
        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                lines[static_cast<std::size_t> (ch)].push (channels[ch][i]);
        return;
    }

    const auto dryDelay = static_cast<std::size_t> (latency);
    for (int i = 0; i < numSamples; ++i)
    {
        const auto r = ratio.next();
        const auto m = mix.next();

        // The read position slides by (1 - ratio) samples per sample relative to the writer.
        // Head 2 sits exactly on the dry delay at phase 0; at unity pitch the phase settles
        // there, so 0 st is a pure delay of 'latency' samples (no comb filtering).
        if (std::abs (r - 1.0f) < 1.0e-5f)
            phase += (0.0f - (phase > 0.5f ? phase - 1.0f : phase)) * 0.002f;
        else
            phase += (1.0f - r) / window;
        phase -= std::floor (phase);
        const auto p2 = phase + 0.5f >= 1.0f ? phase - 0.5f : phase + 0.5f;
        const auto g1 = std::sin (pi * phase) * std::sin (pi * phase);
        const auto g2 = 1.0f - g1;
        const auto d1 = 2.0f + phase * window;
        const auto d2 = 2.0f + p2 * window;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& line = lines[static_cast<std::size_t> (ch)];
            line.push (channels[ch][i]);
            const auto wet = g1 * line.readCubic (d1) + g2 * line.readCubic (d2);
            const auto dry = line.readInteger (dryDelay);
            channels[ch][i] = dry + m * (wet - dry);
        }
    }
}

//==============================================================================
void Equalizer::prepare (double newSampleRate, int)
{
    sampleRate = newSampleRate;
    for (auto* s : { &lowHz, &lowGain, &midHz, &midGain, &midQ, &highHz, &highGain })
        s->prepare (sampleRate, 40.0f);
    wet.prepare (sampleRate, 15.0f);
    firstUpdate = true;
    reset();
}

void Equalizer::reset() noexcept
{
    for (auto& ch : bands)
        for (auto& b : ch)
            b.reset();
    for (auto* s : { &lowHz, &lowGain, &midHz, &midGain, &midQ, &highHz, &highGain, &wet })
        s->snapToTarget();
    updateCoefficients();
}

void Equalizer::setParameters (const Parameters& p) noexcept
{
    lowHz.setTarget (std::clamp (p.lowHz, minLowHz, maxLowHz));
    lowGain.setTarget (std::clamp (p.lowGainDb, -maxGainDb, maxGainDb));
    midHz.setTarget (std::clamp (p.midHz, minMidHz, maxMidHz));
    midGain.setTarget (std::clamp (p.midGainDb, -maxGainDb, maxGainDb));
    midQ.setTarget (std::clamp (p.midQ, minQ, maxQ));
    highHz.setTarget (std::clamp (p.highHz, minHighHz, maxHighHz));
    highGain.setTarget (std::clamp (p.highGainDb, -maxGainDb, maxGainDb));
    wet.setTarget (p.enabled ? 1.0f : 0.0f);
    if (firstUpdate)
    {
        for (auto* s : { &lowHz, &lowGain, &midHz, &midGain, &midQ, &highHz, &highGain, &wet })
            s->snapToTarget();
        updateCoefficients();
        firstUpdate = false;
    }
}

void Equalizer::updateCoefficients() noexcept
{
    const auto lo = Biquad::lowShelf (lowHz.getCurrent(), lowGain.getCurrent(), sampleRate);
    const auto mid = Biquad::peaking (midHz.getCurrent(), midQ.getCurrent(), midGain.getCurrent(), sampleRate);
    const auto hi = Biquad::highShelf (highHz.getCurrent(), highGain.getCurrent(), sampleRate);
    for (auto& ch : bands)
    {
        ch[0].setCoefficients (lo);
        ch[1].setCoefficients (mid);
        ch[2].setCoefficients (hi);
    }
}

float Equalizer::magnitudeDb (const Parameters& p, float hz, double sr) noexcept
{
    if (! p.enabled)
        return 0.0f;
    return Biquad::lowShelf (std::clamp (p.lowHz, minLowHz, maxLowHz), std::clamp (p.lowGainDb, -maxGainDb, maxGainDb), sr).magnitudeDb (hz, sr)
           + Biquad::peaking (std::clamp (p.midHz, minMidHz, maxMidHz), std::clamp (p.midQ, minQ, maxQ), std::clamp (p.midGainDb, -maxGainDb, maxGainDb), sr)
                 .magnitudeDb (hz, sr)
           + Biquad::highShelf (std::clamp (p.highHz, minHighHz, maxHighHz), std::clamp (p.highGainDb, -maxGainDb, maxGainDb), sr).magnitudeDb (hz, sr);
}

void Equalizer::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = std::min (numChannels, maxChannels);
    if (wet.getTarget() == 0.0f && wet.getCurrent() < 1.0e-6f)
    {
        wet.snapToTarget();
        if (wasActive)
        {
            for (auto& ch : bands)
                for (auto& b : ch)
                    b.reset();
            wasActive = false;
        }
        return;
    }
    wasActive = true;

    for (int i = 0; i < numSamples; ++i)
    {
        for (auto* s : { &lowHz, &lowGain, &midHz, &midGain, &midQ, &highHz, &highGain })
            s->next();
        if (i % coefficientInterval == 0)
            updateCoefficients();
        const auto w = wet.next();
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& b = bands[static_cast<std::size_t> (ch)];
            const auto in = channels[ch][i];
            const auto out = sanitise (b[2].process (b[1].process (b[0].process (in))));
            channels[ch][i] = in + w * (out - in);
        }
    }
}

//==============================================================================
void StereoWidth::prepare (double newSampleRate, int)
{
    sampleRate = newSampleRate;
    width.prepare (sampleRate, 30.0f);
    enabledGain.prepare (sampleRate, 15.0f);
    bassHz.prepare (sampleRate, 40.0f);
    firstUpdate = true;
    reset();
}

void StereoWidth::reset() noexcept
{
    sideSplit.reset();
    for (auto* s : { &width, &enabledGain, &bassHz })
        s->snapToTarget();
}

void StereoWidth::setParameters (const Parameters& p) noexcept
{
    width.setTarget (std::clamp (p.width, 0.0f, maxWidth));
    enabledGain.setTarget (p.enabled ? 1.0f : 0.0f);
    const auto hz = std::clamp (p.monoBassHz, 0.0f, maxMonoBassHz);
    bassHz.setTarget (std::max (20.0f, hz));
    const bool wantBass = hz >= 20.0f;
    if (wantBass && ! monoBassOn)
        sideSplit.reset();
    monoBassOn = wantBass;
    if (firstUpdate)
    {
        for (auto* s : { &width, &enabledGain, &bassHz })
            s->snapToTarget();
        firstUpdate = false;
    }
}

void StereoWidth::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    if (numChannels < 2)
        return; // nothing to widen in mono
    if (enabledGain.getTarget() == 0.0f && enabledGain.getCurrent() < 1.0e-6f)
    {
        enabledGain.snapToTarget();
        return;
    }

    for (int i = 0; i < numSamples; ++i)
    {
        const auto e = enabledGain.next();
        const auto w = 1.0f + e * (width.next() - 1.0f); // fades from unity width when switching
        const auto bass = bassHz.next();
        if (monoBassOn && i % 32 == 0)
            sideSplit.setCutoff (bass, sampleRate);

        const auto l = channels[0][i], r = channels[1][i];
        const auto mid = 0.5f * (l + r);
        auto side = 0.5f * (l - r);
        // Mono bass: a true 12 dB/oct high-pass on the side signal. (Subtracting a low-pass
        // output would leave a phase residue near the split: only about -9 dB an octave below.)
        if (monoBassOn)
            side += e * (sideSplit.highpass (side) - side);
        side *= w;
        const auto trim = w > 1.0f ? std::pow (2.0f / (1.0f + w * w), 0.35f) : 1.0f;
        channels[0][i] = (mid + side) * trim;
        channels[1][i] = (mid - side) * trim;
    }
}
} // namespace sfx::dsp
