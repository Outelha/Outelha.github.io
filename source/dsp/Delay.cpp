#include "Delay.h"

namespace sfx::dsp
{
void Delay::prepare (double newSampleRate, int)
{
    sampleRate = newSampleRate;
    const auto maxSamples = static_cast<std::size_t> (std::ceil (maxTimeMs * 0.0011 * sampleRate)) + 16;
    for (auto& l : lines)
        l.prepare (maxSamples);
    time.prepare (sampleRate, 120.0f); // tape-style glide when the time changes
    for (auto* s : { &feedback, &lowCutHz, &highCutHz, &width, &mix })
        s->prepare (sampleRate, 30.0f);
    instability.prepare (sampleRate, 100.0f);
    drift.prepare (sampleRate, 100.0f);
    for (auto* s : { &drive, &modDepth, &modRate })
        s->prepare (sampleRate, 40.0f);
    freezeAmount.prepare (sampleRate, 25.0f);
    character.prepare (sampleRate, 60.0f);
    wobble.prepare (sampleRate, 1.3f, 0xdeadbeu);
    wander.prepare (sampleRate, 0.15f, 0x5eed01u);
    jitter.prepare (sampleRate, 14.0f, 0x5eed02u);
    firstUpdate = true;
    reset();
}

void Delay::reset() noexcept
{
    for (auto& l : lines)
        l.reset();
    for (auto& f : lowCut)
        f.reset();
    for (auto& f : highCut)
        f.reset();
    for (auto* s : { &time, &feedback, &lowCutHz, &highCutHz, &width, &mix, &drift, &instability, &drive, &modDepth, &modRate,
                     &freezeAmount, &character })
        s->snapToTarget();
    for (auto& c : colour)
        c.reset();
    modPhase = 0.0f;
    isIdle = false;
}

void Delay::setParameters (const Parameters& p, double bpm) noexcept
{
    const auto seconds = p.sync ? divisionSeconds (p.division, bpm) : std::clamp (p.timeMs, minTimeMs, maxTimeMs) * 0.001f;
    time.setTarget (std::clamp (seconds, minTimeMs * 0.001f, maxTimeMs * 0.001f) * static_cast<float> (sampleRate));
    feedback.setTarget (std::clamp (p.feedback, 0.0f, maxFeedback));
    lowCutHz.setTarget (std::clamp (p.lowCutHz, 20.0f, 2000.0f));
    highCutHz.setTarget (std::clamp (p.highCutHz, 1000.0f, 20000.0f));
    width.setTarget (std::clamp (p.width, 0.0f, 1.0f));
    mix.setTarget (p.enabled ? std::clamp (p.mix, 0.0f, 1.0f) : 0.0f);
    pingPong = p.pingPong;
    drive.setTarget (std::clamp (p.drive, 0.0f, 1.0f));
    modDepth.setTarget (std::clamp (p.modDepth, 0.0f, 1.0f));
    modRate.setTarget (std::clamp (p.modRateHz, minModRateHz, maxModRateHz));
    freezeAmount.setTarget (p.freeze ? 1.0f : 0.0f);
    // The mode character crossfades (0 -> 1) instead of switching, so changing it is click-free.
    if (p.mode != mode)
    {
        previousMode = mode == Mode::digital ? p.mode : mode;
        mode = p.mode;
        if (! firstUpdate)
            character.snap (mode == Mode::digital ? 1.0f : 0.0f);
    }
    character.setTarget (mode == Mode::digital ? 0.0f : 1.0f);

    if (firstUpdate)
    {
        for (auto* s : { &time, &feedback, &lowCutHz, &highCutHz, &width, &mix, &drive, &modDepth, &modRate, &freezeAmount, &character })
            s->snapToTarget();
        firstUpdate = false;
    }
}

void Delay::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = std::min (numChannels, 2);

    if (mix.getTarget() == 0.0f && mix.getCurrent() < 1.0e-6f)
    {
        mix.snapToTarget();
        if (! isIdle)
        {
            reset();
            isIdle = true;
        }
        return;
    }
    isIdle = false;

    const bool stereo = numChannels == 2;
    const auto msToSamples = 0.001f * static_cast<float> (sampleRate);

    for (int i = 0; i < numSamples; ++i)
    {
        const auto t = time.next();
        const auto fb = feedback.next();
        const auto lc = lowCutHz.next();
        const auto hc = highCutHz.next();
        const auto w = width.next();
        const auto m = mix.next();
        const auto unstable = instability.next();
        const auto slow = drift.next();
        const auto drv = drive.next();
        const auto md = modDepth.next();
        const auto mr = modRate.next();
        const auto frz = freezeAmount.next();
        const auto chr = character.next();
        // Which coloured character is (or was) active while 'character' fades.
        const auto colourMode = mode == Mode::digital ? previousMode : mode;

        if (i % coefficientInterval == 0)
            for (std::size_t c = 0; c < 2; ++c)
            {
                lowCut[c].setCutoff (lc, sampleRate);
                highCut[c].setCutoff (hc, sampleRate);
                colour[c].setCutoff (colourMode == Mode::analog ? 3200.0f : 5500.0f, sampleRate);
            }

        // Drift: up to 4 ms slow wander. Unstable: 2 ms wobble plus 0.3 ms fast jitter.
        auto movementMs = slow * 4.0f * wander.next() + unstable * (2.0f * wobble.next() + 0.3f * jitter.next());
        // Mod: sine time modulation (chorused repeats); the tape character adds its own slow wow.
        if (md > 0.0f || chr > 0.0f)
        {
            modPhase += mr / static_cast<float> (sampleRate);
            modPhase -= std::floor (modPhase);
            const auto wowMs = colourMode == Mode::tape ? 0.6f * chr : 0.0f;
            movementMs += (md * maxModMs + wowMs) * std::sin (twoPi * modPhase);
        }
        // Freeze holds the loop as it is: no movement, so the frozen repeats stay in place.
        movementMs *= 1.0f - frz;
        const auto readDelay = std::max (1.0f, t - 1.0f + movementMs * msToSamples);

        const auto inL = channels[0][i];
        const auto inR = stereo ? channels[1][i] : inL;

        std::array<float, 2> echo { lines[0].readCubic (readDelay), lines[1].readCubic (readDelay) };

        // Filter + soft-saturate the feedback so high settings stay musical and bounded.
        // Drive pushes the repeats harder into the saturator (pre-gain g, post-gain 1/g:
        // quiet repeats keep their level, loud ones are compressed and coloured). At
        // drive 0 this is exactly the original gentle limiter.
        const auto g = 1.0f + 7.0f * drv + 2.0f * chr;
        const auto invG = 1.0f / g;
        std::array<float, 2> fbSig {};
        for (std::size_t c = 0; c < 2; ++c)
        {
            auto x = highCut[c].lowpass (lowCut[c].highpass (echo[c]));
            if (chr > 0.0f)
            {
                x += chr * (colour[c].process (x) - x);
                if (colourMode == Mode::tape)
                    x += chr * 0.08f * x * x; // asymmetric (even-harmonic) bend before the clip
                else
                    x += chr * 0.0015f * clockNoise.nextBipolar();
            }
            fbSig[c] = g == 1.0f ? std::tanh (fb * x) : std::tanh (fb * x * g) * invG;
        }

        // Freeze: crossfade to a unity-gain loop of the unfiltered repeats and mute the input.
        // The loop only recirculates what is already in the buffer, so it cannot grow.
        const auto inGain = 1.0f - frz;
        if (frz > 0.0f)
            for (std::size_t c = 0; c < 2; ++c)
                fbSig[c] += frz * (std::clamp (echo[c], -2.0f, 2.0f) - fbSig[c]);

        if (pingPong && stereo)
        {
            // Mono input enters the left line; each repeat crosses to the other side.
            lines[0].push (sanitise (inGain * 0.5f * (inL + inR) + fbSig[1]));
            lines[1].push (sanitise (fbSig[0]));
        }
        else
        {
            lines[0].push (sanitise (inGain * inL + fbSig[0]));
            lines[1].push (sanitise (inGain * inR + fbSig[1]));
        }

        float dryGain, wetGain;
        equalPowerMix (m, dryGain, wetGain);

        if (stereo)
        {
            const auto mid = 0.5f * (echo[0] + echo[1]);
            const auto side = 0.5f * (echo[0] - echo[1]) * w;
            channels[0][i] = inL * dryGain + (mid + side) * wetGain;
            channels[1][i] = inR * dryGain + (mid - side) * wetGain;
        }
        else
        {
            channels[0][i] = inL * dryGain + echo[0] * wetGain;
        }
    }
}
} // namespace sfx::dsp
