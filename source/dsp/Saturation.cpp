#include "Saturation.h"

namespace sfx::dsp
{
namespace
{
constexpr float warmBias = 0.35f;
constexpr float referenceLevel = 0.25f; // -12 dBFS
constexpr float toneSplitHz = 1000.0f;
constexpr float toneRangeDb = 6.0f;
} // namespace

float Saturation::shape (Mode mode, float x) noexcept
{
    switch (mode)
    {
        case Mode::soft:
            return std::tanh (x);
        case Mode::warm:
            return std::tanh (x + warmBias) - std::tanh (warmBias);
        case Mode::hard:
            return std::clamp (x, -1.0f, 1.0f);
        case Mode::fuzz:
        {
            // Asymmetric exponential clip: the positive half saturates harder.
            const auto y = x >= 0.0f ? 1.0f - std::exp (-2.0f * x) : -0.8f * (1.0f - std::exp (1.6f * x));
            return y;
        }
        case Mode::fold:
            // Smooth folding: a sine of the input keeps folding back as drive increases.
            return std::sin (std::clamp (x, -12.0f, 12.0f) * (pi * 0.5f));
    }
    return x;
}

float Saturation::compensationGain (Mode mode, float driveGain) noexcept
{
    const auto in = referenceLevel * driveGain;
    if (mode == Mode::fold)
        return 1.0f; // folding is not monotonic: a level match would be meaningless
    const auto out = 0.5f * (std::abs (shape (mode, in)) + std::abs (shape (mode, -in)));
    return out > 1.0e-6f ? referenceLevel / out : 1.0f;
}

float Saturation::bandwidthToQ (float octaves) noexcept
{
    const auto n = std::clamp (octaves, minBandwidth, maxBandwidth);
    const auto p = std::pow (2.0f, n);
    return std::sqrt (p) / (p - 1.0f);
}

void Saturation::updateEmphasis() noexcept
{
    const auto f = focusHz.getCurrent(), db = focusDb.getCurrent(), q = focusQ.getCurrent();
    const auto pre = Biquad::peaking (f, q, db, sampleRate);
    const auto post = Biquad::peaking (f, q, -db, sampleRate);
    for (auto& ch : state)
    {
        ch.emphasis.setCoefficients (pre);
        ch.deEmphasis.setCoefficients (post);
    }
}

void Saturation::prepare (double newSampleRate, int)
{
    sampleRate = newSampleRate;

    for (auto* s : { &driveGain, &compGain, &outGain, &mix, &lowGain, &highGain })
        s->prepare (sampleRate, 20.0f);

    drift.prepare (sampleRate, 100.0f);
    instability.prepare (sampleRate, 100.0f);
    for (auto* s : { &focusHz, &focusDb, &focusQ })
        s->prepare (sampleRate, 40.0f);
    driveWander.prepare (sampleRate, 0.15f, 0x5a7u);
    driveFlicker.prepare (sampleRate, 8.0f, 0x5a8u);
    modeFadeLength = std::max (1, static_cast<int> (sampleRate * 0.01)); // 10 ms
    firstUpdate = true;
    reset();
}

void Saturation::reset() noexcept
{
    for (auto& ch : state)
    {
        ch.dc.prepare (sampleRate);
        ch.dc.reset();
        ch.toneSplit.setCutoff (toneSplitHz, sampleRate);
        ch.toneSplit.reset();
        ch.emphasis.reset();
        ch.deEmphasis.reset();
    }
    modeFadeRemaining = 0;
    previousMode = params.mode;
    for (auto* s : { &driveGain, &compGain, &outGain, &mix, &lowGain, &highGain, &focusHz, &focusDb, &focusQ })
        s->snapToTarget();
    updateEmphasis();
}

void Saturation::setParameters (const Parameters& p) noexcept
{
    if (! firstUpdate && p.mode != params.mode)
    {
        previousMode = params.mode;
        modeFadeRemaining = modeFadeLength;
    }

    params = p;

    const auto drive = dbToGain (std::clamp (p.driveDb, minDriveDb, maxDriveDb));
    const auto tone = std::clamp (p.tone, -1.0f, 1.0f);

    driveGain.setTarget (drive);
    compGain.setTarget (compensationGain (p.mode, drive));
    outGain.setTarget (dbToGain (std::clamp (p.outputDb, minOutputDb, maxOutputDb)));
    mix.setTarget (p.enabled ? std::clamp (p.mix, 0.0f, 1.0f) : 0.0f);
    lowGain.setTarget (dbToGain (-tone * toneRangeDb));
    highGain.setTarget (dbToGain (tone * toneRangeDb));
    focusHz.setTarget (std::clamp (p.focusHz, minFocusHz, maxFocusHz));
    focusDb.setTarget (std::clamp (p.focus, 0.0f, 1.0f) * maxFocusDb);
    focusQ.setTarget (bandwidthToQ (p.focusBandwidth));

    if (firstUpdate)
    {
        for (auto* s : { &driveGain, &compGain, &outGain, &mix, &lowGain, &highGain, &focusHz, &focusDb, &focusQ })
            s->snapToTarget();
        updateEmphasis();
        previousMode = p.mode;
        firstUpdate = false;
    }
}

void Saturation::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = std::min (numChannels, maxChannels);

    // Fully bypassed and settled: leave the buffer untouched (bit-exact dry).
    if (mix.getTarget() == 0.0f && mix.getCurrent() < 1.0e-6f)
    {
        mix.snapToTarget();
        return;
    }

    // The emphasis pair only runs while focus is (or is fading) above zero, so presets that
    // do not use it are processed exactly as before.
    const bool focusActive = focusDb.getTarget() > 0.0f || focusDb.getCurrent() > 1.0e-4f;
    if (! focusActive && focusWasActive)
        for (auto& ch : state)
        {
            ch.emphasis.reset();
            ch.deEmphasis.reset();
        }
    focusWasActive = focusActive;

    for (int i = 0; i < numSamples; ++i)
    {
        if (focusActive)
        {
            focusHz.next();
            focusDb.next();
            focusQ.next();
            if (i % coefficientInterval == 0)
                updateEmphasis();
        }

        const auto movementDb = 1.5f * drift.next() * driveWander.next() + 1.0f * instability.next() * driveFlicker.next();
        const auto g = driveGain.next() * (movementDb != 0.0f ? dbToGain (movementDb) : 1.0f);
        const auto comp = compGain.next() * outGain.next();
        const auto wetAmount = mix.next();
        const auto lo = lowGain.next();
        const auto hi = highGain.next();

        float fade = 0.0f;
        if (modeFadeRemaining > 0)
            fade = static_cast<float> (modeFadeRemaining--) / static_cast<float> (modeFadeLength);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& st = state[static_cast<std::size_t> (ch)];
            const auto dry = channels[ch][i];
            const auto driven = (focusActive ? st.emphasis.process (dry) : dry) * g;

            auto wet = shape (params.mode, driven);
            if (fade > 0.0f)
                wet = wet * (1.0f - fade) + shape (previousMode, driven) * fade;
            if (focusActive)
                wet = st.deEmphasis.process (wet);

            wet = st.dc.process (wet) * comp;

            const auto low = st.toneSplit.process (wet);
            wet = low * lo + (wet - low) * hi;

            channels[ch][i] = dry + wetAmount * sanitise (wet - dry);
        }
    }
}
} // namespace sfx::dsp
