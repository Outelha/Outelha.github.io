#include "Tape.h"

namespace sfx::dsp
{
namespace
{
constexpr float bias = 0.12f;
float magnetise (float x) noexcept { return std::tanh (x + bias) - std::tanh (bias); }
} // namespace

void Tape::prepare (double newSampleRate, int)
{
    sampleRate = newSampleRate;
    // 0.7 sized the line for the wow/flutter swing only; when Drift/Unstable push the swing
    // past it, the read position is clamped at that size. That clamp is part of the sound of
    // existing presets, so it is kept exactly (legacyReadLimit) and Scrape gets extra room.
    const auto legacyDelay = static_cast<std::size_t> (std::ceil ((maxWowMs * 2.0f + maxFlutterMs * 2.0f + 2.0f) * 0.001 * sampleRate)) + 8;
    legacyReadLimit = static_cast<float> (legacyDelay - 2);
    const auto maxDelay = legacyDelay + static_cast<std::size_t> (std::ceil (maxScrapeMs * 2.0f * 0.001 * sampleRate)) + 2;
    for (auto& d : delays)
        d.prepare (maxDelay);

    for (auto* s : { &drive, &comp, &noiseLevel, &mix })
        s->prepare (sampleRate, 30.0f);
    for (auto* s : { &wow, &flutter, &age, &drift, &instability })
        s->prepare (sampleRate, 80.0f);
    baseDelay.prepare (sampleRate, 300.0f);
    for (auto* s : { &wowRate, &flutterRate, &scrape, &flux, &lowCutHz })
        s->prepare (sampleRate, 60.0f);
    fluxDrift.prepare (sampleRate, 4.0f, 0xf1a7u);

    wowDrift.prepare (sampleRate, 0.7f, 0xabcdefu);
    flutterDrift.prepare (sampleRate, 9.0f, 0x13579bu);
    dropout.prepare (sampleRate, 3.0f, 0x2468acu);

    firstUpdate = true;
    reset();
}

void Tape::reset() noexcept
{
    for (auto& d : delays)
        d.reset();
    for (std::size_t c = 0; c < maxChannels; ++c)
    {
        dc[c].prepare (sampleRate);
        dc[c].reset();
        headLoss[c].reset();
        hissFilter[c].setCutoff (7000.0f, sampleRate);
        hissFilter[c].reset();
        lowCut[c].reset();
        fluxTone[c].reset();
    }
    scrapeBand.reset();
    wowPhase = flutterPhase = 0.0f;
    for (auto* s : { &drive, &comp, &wow, &flutter, &noiseLevel, &age, &mix, &drift, &instability, &baseDelay, &wowRate, &flutterRate,
                     &scrape, &flux, &lowCutHz })
        s->snapToTarget();
}

void Tape::setParameters (const Parameters& p) noexcept
{
    const auto g = dbToGain (std::clamp (p.driveDb, 0.0f, maxDriveDb));
    drive.setTarget (g);
    // Keep perceived level roughly constant as drive increases (reference -12 dBFS).
    comp.setTarget (0.25f / std::max (1.0e-4f, 0.5f * (std::abs (magnetise (0.25f * g)) + std::abs (magnetise (-0.25f * g)))));
    wow.setTarget (std::clamp (p.wow, 0.0f, 1.0f));
    flutter.setTarget (std::clamp (p.flutter, 0.0f, 1.0f));
    noiseLevel.setTarget (std::clamp (p.noise, 0.0f, 1.0f));
    age.setTarget (std::clamp (p.age, 0.0f, 1.0f));
    mix.setTarget (p.enabled ? std::clamp (p.mix, 0.0f, 1.0f) : 0.0f);

    wowRate.setTarget (std::clamp (p.wowRateHz, minWowRateHz, maxWowRateHz));
    flutterRate.setTarget (std::clamp (p.flutterRateHz, minFlutterRateHz, maxFlutterRateHz));
    scrape.setTarget (std::clamp (p.scrape, 0.0f, 1.0f));
    flux.setTarget (std::clamp (p.flux, 0.0f, 1.0f));
    const auto lc = std::clamp (p.lowCutHz, minLowCutHz, maxLowCutHz);
    lowCutHz.setTarget (lc);
    const bool wantLowCut = lc > minLowCutHz + 0.5f;
    if (wantLowCut && ! lowCutOn)
        for (auto& f : lowCut)
            f.reset();
    lowCutOn = wantLowCut;

    paramWow = std::clamp (p.wow, 0.0f, 1.0f);
    paramFlutter = std::clamp (p.flutter, 0.0f, 1.0f);
    paramScrape = std::clamp (p.scrape, 0.0f, 1.0f);
    updateBaseDelay();

    if (firstUpdate)
    {
        for (auto* s : { &drive, &comp, &wow, &flutter, &noiseLevel, &age, &mix, &drift, &instability, &baseDelay, &wowRate, &flutterRate,
                         &scrape, &flux, &lowCutHz })
            s->snapToTarget();
        firstUpdate = false;
    }
}

void Tape::setMovement (Movement m) noexcept
{
    movement.drift = std::clamp (m.drift, 0.0f, 1.0f);
    movement.unstable = std::clamp (m.unstable, 0.0f, 1.0f);
    drift.setTarget (movement.drift);
    instability.setTarget (movement.unstable);
    updateBaseDelay();
}

void Tape::updateBaseDelay() noexcept
{
    // The delay centre only needs to be as large as the total modulation swing.
    const auto swingMs = (paramWow + 0.6f * movement.drift) * maxWowMs + (paramFlutter + 0.6f * movement.unstable) * maxFlutterMs
                         + paramScrape * maxScrapeMs;
    baseDelay.setTarget ((swingMs + 0.3f) * 0.001f * static_cast<float> (sampleRate));
}

void Tape::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = std::min (numChannels, maxChannels);

    if (mix.getTarget() == 0.0f && mix.getCurrent() < 1.0e-6f)
    {
        mix.snapToTarget();
        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                delays[static_cast<std::size_t> (ch)].push (channels[ch][i]);
        return;
    }

    const auto sr = static_cast<float> (sampleRate);
    const auto msToSamples = 0.001f * sr;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto g = drive.next();
        const auto c = comp.next();
        const auto w = wow.next();
        const auto f = flutter.next();
        const auto n = noiseLevel.next();
        const auto a = age.next();
        const auto m = mix.next();
        const auto slow = drift.next();
        const auto unstable = instability.next();
        const auto centre = baseDelay.next();
        const auto wr = wowRate.next();
        const auto fr = flutterRate.next();
        const auto sc = scrape.next();
        const auto fx = flux.next();
        const auto lc = lowCutHz.next();

        if (i % coefficientInterval == 0)
        {
            // Head loss: 18 kHz when new, down to ~3.5 kHz when worn.
            const auto cutoff = 18000.0f * std::pow (3500.0f / 18000.0f, a);
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const auto cc = static_cast<std::size_t> (ch);
                headLoss[cc].setCutoff (cutoff, sampleRate, 0.75f);
                if (lowCutOn)
                    lowCut[cc].setCutoff (lc, sampleRate, 0.6f);
                fluxTone[cc].setCutoff (cutoff * 0.5f, sampleRate);
            }
            scrapeBand.setCutoff (85.0f, sampleRate, 0.9f);
        }

        // Wow: slow sine with a drifting rate; flutter: faster sine plus random component.
        // The two have independent rates so they never move in step.
        const auto wowHz = wr * (1.0f + 0.3f * wowDrift.next());
        wowPhase += wowHz / sr;
        wowPhase -= std::floor (wowPhase);
        flutterPhase += fr / sr;
        flutterPhase -= std::floor (flutterPhase);

        const auto wowMod = (w + 0.6f * slow) * maxWowMs * std::sin (twoPi * wowPhase);
        const auto flutterMod = (f + 0.6f * unstable) * maxFlutterMs
                                * (0.7f * std::sin (twoPi * flutterPhase) + 0.3f * flutterDrift.next());
        // Scrape flutter: band-limited noise around 85 Hz moves the read head by a few
        // microseconds, which roughens sustained notes without audible vibrato.
        const auto scrapeMod = sc > 0.0f ? sc * maxScrapeMs * std::clamp (3.0f * scrapeBand.process (scrapeNoise.nextBipolar()).band, -1.0f, 1.0f) : 0.0f;
        const auto modSamples = (wowMod + flutterMod + scrapeMod) * msToSamples;
        const auto readLimit = sc > 0.0f ? legacyReadLimit + sc * maxScrapeMs * 2.0f * msToSamples : legacyReadLimit;

        // Dropouts: random dips in level, only with age.
        auto dip = 1.0f - std::max (a * a * 0.6f, unstable * 0.35f) * std::max (0.0f, dropout.next());
        // Flux: uneven magnetisation, a gentle random level (up to -3 dB) and treble movement.
        const auto fluxValue = fx > 0.0f ? 0.5f + 0.5f * fluxDrift.next() : 0.0f;
        dip *= 1.0f - 0.3f * fx * fluxValue;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto cc = static_cast<std::size_t> (ch);
            const auto dry = channels[ch][i];
            auto x = dc[cc].process (magnetise (dry * g)) * c;
            delays[cc].push (x);
            x = delays[cc].readCubic (std::clamp (centre + modSamples, 1.0f, readLimit));
            x = headLoss[cc].lowpass (x) * dip;
            if (fx > 0.0f)
                x += 0.6f * fx * fluxValue * (fluxTone[cc].process (x) - x);
            if (lowCutOn)
                x = lowCut[cc].highpass (x);
            x += n * 0.03f * hissFilter[cc].process (hiss[cc].nextBipolar());
            channels[ch][i] = dry + m * (x - dry);
        }
    }
}
} // namespace sfx::dsp
