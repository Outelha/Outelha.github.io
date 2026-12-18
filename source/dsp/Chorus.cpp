#include "Chorus.h"

namespace sfx::dsp
{
float Chorus::lfo (float phase, float triangle) noexcept
{
    // The sine uses the unwrapped phase exactly as 0.7 did, so sine presets stay bit-identical.
    const auto sine = std::sin (twoPi * phase);
    if (triangle <= 0.0f)
        return sine;
    phase -= std::floor (phase);
    // Triangle in [-1, 1] with the same phase as the sine (peak at 0.25).
    const auto tri = phase < 0.25f ? 4.0f * phase : phase < 0.75f ? 2.0f - 4.0f * phase : 4.0f * phase - 4.0f;
    return sine + triangle * (tri - sine);
}

void Chorus::prepare (double newSampleRate, int)
{
    sampleRate = newSampleRate;

    const auto maxSamples = static_cast<std::size_t> (
        std::ceil ((maxDelayMs + maxModulationMs + 2.0f) * 0.001 * sampleRate));

    for (auto& d : delays)
        d.prepare (maxSamples);

    rate.prepare (sampleRate, 50.0f);
    depthMs.prepare (sampleRate, 50.0f);
    delaySamples.prepare (sampleRate, 80.0f);
    mix.prepare (sampleRate, 20.0f);
    feedback.prepare (sampleRate, 30.0f);
    width.prepare (sampleRate, 30.0f);
    drift.prepare (sampleRate, 100.0f);
    instability.prepare (sampleRate, 100.0f);
    rateWander.prepare (sampleRate, 0.2f, 0xc0ffee1u);
    delayWander.prepare (sampleRate, 0.12f, 0xc0ffee2u);
    jitterL.prepare (sampleRate, 7.0f, 0xc0ffee3u);
    jitterR.prepare (sampleRate, 7.0f, 0xc0ffee4u);
    drive.prepare (sampleRate, 40.0f);
    triangleAmount.prepare (sampleRate, 40.0f);

    firstUpdate = true;
    reset();
}

void Chorus::reset() noexcept
{
    for (auto& d : delays)
        d.reset();
    lfoPhase = 0.0f;
    lastWet = {};
    for (auto& t : bbdTone)
        t.reset();
    for (auto* s : { &rate, &depthMs, &delaySamples, &mix, &feedback, &width, &drift, &instability, &drive, &triangleAmount })
        s->snapToTarget();
}

void Chorus::setParameters (const Parameters& p) noexcept
{
    const auto centreMs = std::clamp (p.delayMs, minDelayMs, maxDelayMs);
    // Never let the swing reach the write head.
    const auto swingMs = std::clamp (p.depth, 0.0f, 1.0f) * std::min (maxModulationMs, centreMs - 1.0f);

    rate.setTarget (std::clamp (p.rateHz, minRateHz, maxRateHz));
    depthMs.setTarget (swingMs);
    delaySamples.setTarget (centreMs * 0.001f * static_cast<float> (sampleRate));
    mix.setTarget (p.enabled ? std::clamp (p.mix, 0.0f, 1.0f) : 0.0f);
    feedback.setTarget (std::clamp (p.feedback, 0.0f, maxFeedback));
    width.setTarget (std::clamp (p.width, 0.0f, 1.0f));
    drive.setTarget (std::clamp (p.drive, 0.0f, 1.0f));
    triangleAmount.setTarget (p.waveform == Waveform::triangle ? 1.0f : 0.0f);

    if (firstUpdate)
    {
        for (auto* s : { &rate, &depthMs, &delaySamples, &mix, &feedback, &width, &drift, &instability, &drive, &triangleAmount })
            s->snapToTarget();
        firstUpdate = false;
    }
}

void Chorus::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = std::min (numChannels, maxChannels);

    if (mix.getTarget() == 0.0f && mix.getCurrent() < 1.0e-6f)
    {
        // Keep the delay lines warm so re-enabling does not start from silence.
        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                delays[static_cast<std::size_t> (ch)].push (channels[ch][i]);
        mix.snapToTarget();
        lastWet = {};
        return;
    }

    const auto msToSamples = 0.001f * static_cast<float> (sampleRate);
    const auto invSampleRate = 1.0f / static_cast<float> (sampleRate);

    for (int i = 0; i < numSamples; ++i)
    {
        const auto slow = drift.next();
        const auto unstable = instability.next();
        const auto r = rate.next() * (1.0f + 0.4f * slow * rateWander.next());
        const auto swing = depthMs.next() * msToSamples;
        const auto centre = delaySamples.next() + slow * 2.0f * msToSamples * delayWander.next();
        const auto m = mix.next();
        const auto fb = feedback.next();
        const auto w = width.next();
        const std::array<float, maxChannels> jitter { unstable * 0.6f * msToSamples * jitterL.next(),
                                                      unstable * 0.6f * msToSamples * jitterR.next() };

        float dryGain, wetGain;
        equalPowerMix (m, dryGain, wetGain);
        const auto drv = drive.next();
        const auto tri = triangleAmount.next();
        if (drv > 0.0f && i % 32 == 0)
            for (auto& t : bbdTone)
                t.setCutoff (12000.0f - 7000.0f * drv, sampleRate);

        std::array<float, maxChannels> wet {};
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto c = static_cast<std::size_t> (ch);
            auto& line = delays[c];
            // Feedback is soft-limited so high settings ring but never run away.
            line.push (channels[ch][i] + std::tanh (fb * lastWet[c]));

            float sum = 0.0f;
            for (int v = 0; v < voicesPerChannel; ++v)
            {
                // Voices 180 degrees apart within a channel, channels 90 degrees apart.
                const auto phase = lfoPhase + 0.5f * static_cast<float> (v) + 0.25f * static_cast<float> (ch);
                sum += line.readCubic (centre + jitter[c] + swing * lfo (phase, tri));
            }
            wet[c] = sum * (1.0f / static_cast<float> (voicesPerChannel));
            if (drv > 0.0f)
            {
                // Analog voices: soft clipping with level compensation plus bucket-brigade darkening.
                const auto g = 1.0f + 5.0f * drv;
                const auto shaped = std::tanh (wet[c] * g) / g * (1.0f + 0.6f * drv);
                wet[c] += drv * (bbdTone[c].process (shaped) - wet[c]);
            }
            lastWet[c] = wet[c];
        }

        if (numChannels == 2)
        {
            const auto mid = 0.5f * (wet[0] + wet[1]);
            const auto side = 0.5f * (wet[0] - wet[1]) * w;
            wet[0] = mid + side;
            wet[1] = mid - side;
        }

        for (int ch = 0; ch < numChannels; ++ch)
            channels[ch][i] = channels[ch][i] * dryGain + wet[static_cast<std::size_t> (ch)] * wetGain;

        lfoPhase += r * invSampleRate;
        if (lfoPhase >= 1.0f)
            lfoPhase -= 1.0f;
    }
}
} // namespace sfx::dsp
