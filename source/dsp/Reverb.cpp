#include "Reverb.h"

namespace sfx::dsp
{
namespace
{
// Mutually prime-ish base lengths (ms) for the FDN lines at size scale 1.0.
constexpr std::array<float, Reverb::numLines> baseLineMs { 31.1f, 37.3f, 41.9f, 47.3f, 53.9f, 59.1f, 67.7f, 73.3f };

// Input diffusers, per channel (ms). Slightly different between L and R.
constexpr std::array<std::array<float, 4>, 2> diffuserMs { { { 4.71f, 3.59f, 12.73f, 9.31f },
                                                              { 4.93f, 3.37f, 13.11f, 8.87f } } };

constexpr float modulationDepthSamplesAt48k = 6.0f;

// Mode tables: line-length scale, diffuser coefficient, extra damping (plate is brighter).
constexpr std::array<float, Reverb::numModes> modeLineScale { 1.0f, 0.55f, 0.75f };
constexpr std::array<float, Reverb::numModes> modeDiffusion { 0.6f, 0.55f, 0.72f };
constexpr std::array<float, Reverb::numModes> modeDampingShift { 0.0f, 0.1f, -0.15f };

// Room early reflections: tap times (ms at size 1) and gains, read from the pre-delay line.
constexpr std::array<float, 6> erMs { 7.3f, 11.9f, 17.1f, 23.3f, 29.7f, 37.9f };
constexpr std::array<float, 6> erGainL { 0.55f, -0.42f, 0.36f, 0.28f, -0.22f, 0.17f };
constexpr std::array<float, 6> erGainR { -0.47f, 0.50f, 0.31f, -0.30f, 0.24f, 0.15f };
constexpr float lowSplitHz = 250.0f;
constexpr float modulationBaseHz = 0.3f;

// Output tap signs: two mutually orthogonal patterns for L and R.
constexpr std::array<float, Reverb::numLines> tapL { 1, -1, 1, -1, 1, -1, 1, -1 };
constexpr std::array<float, Reverb::numLines> tapR { 1, 1, -1, -1, 1, 1, -1, -1 };
constexpr std::array<float, Reverb::numLines> inputSign { 1, 1, -1, 1, -1, -1, 1, -1 };
} // namespace

float Reverb::sizeToScale (float size) const noexcept
{
    return minSizeScale + (maxSizeScale - minSizeScale) * std::clamp (size, 0.0f, 1.0f);
}

void Reverb::prepare (double newSampleRate, int)
{
    sampleRate = newSampleRate;
    const auto msToSamples = sampleRate * 0.001;

    // The pre-delay line also feeds the room's early reflections (up to ~40 ms * 1.6 after it).
    for (auto& p : predelay)
        p.prepare (static_cast<std::size_t> (std::ceil ((maxPredelayMs + 70.0) * msToSamples)) + 2);

    for (std::size_t ch = 0; ch < 2; ++ch)
        for (std::size_t d = 0; d < numDiffusers; ++d)
        {
            auto& ap = diffusers[ch][d];
            ap.length = std::max<std::size_t> (1, static_cast<std::size_t> (diffuserMs[ch][d] * msToSamples));
            ap.line.prepare (ap.length + 1);
        }

    const auto modDepth = modulationDepthSamplesAt48k * static_cast<float> (sampleRate / 48000.0);
    for (std::size_t i = 0; i < numLines; ++i)
    {
        const auto maxLen = baseLineMs[i] * maxSizeScale * msToSamples + modDepth * 4.0f + 4.0; // x4: Drift deepens modulation
        lines[i].prepare (static_cast<std::size_t> (std::ceil (maxLen)));
        lineLength[i].prepare (sampleRate, 250.0f);
        modPhase[i] = static_cast<float> (i) / static_cast<float> (numLines);
    }

    predelaySamples.prepare (sampleRate, 100.0f);
    mix.prepare (sampleRate, 20.0f);
    width.prepare (sampleRate, 20.0f);
    erLevel.prepare (sampleRate, 60.0f);
    modAmount.prepare (sampleRate, 100.0f);
    modDepthScale.prepare (sampleRate, 200.0f);
    modRateScale.prepare (sampleRate, 200.0f);
    modDepthScale.snap (1.0f);
    modRateScale.snap (1.0f);

    firstUpdate = true;
    reset();
}

void Reverb::reset() noexcept
{
    for (auto& p : predelay)
        p.reset();
    for (auto& ch : diffusers)
        for (auto& ap : ch)
            ap.line.reset();
    for (auto& l : lines)
        l.reset();
    for (auto& d : damping)
        d.reset();
    for (auto& d : lowSplit)
        d.reset();
    for (auto& s : lineLength)
        s.snapToTarget();
    for (auto* s : { &predelaySamples, &mix, &width, &erLevel, &modAmount })
        s->snapToTarget();
    isIdle = false;
}

void Reverb::setParameters (const Parameters& p) noexcept
{
    params = p;
    params.decaySeconds = std::clamp (p.decaySeconds, minDecaySeconds, maxDecaySeconds);

    const auto msToSamples = static_cast<float> (sampleRate * 0.001);
    mode = static_cast<Mode> (std::clamp (static_cast<int> (p.mode), 0, numModes - 1));
    const auto m = static_cast<std::size_t> (mode);
    const auto scale = sizeToScale (p.size) * modeLineScale[m];
    for (auto& ch : diffusers)
        for (auto& ap : ch)
            ap.g = modeDiffusion[m];
    erLevel.setTarget (mode == Mode::room ? 1.0f : 0.0f);
    modAmount.setTarget (4.0f * std::clamp (p.modulation, 0.0f, 1.0f));
    lowDampingAmount = std::clamp (p.lowDamping, 0.0f, 1.0f);
    for (std::size_t i = 0; i < numLines; ++i)
        lineLength[i].setTarget (baseLineMs[i] * scale * msToSamples);

    predelaySamples.setTarget (std::clamp (p.predelayMs, 0.0f, maxPredelayMs) * msToSamples);
    mix.setTarget (p.enabled ? std::clamp (p.mix, 0.0f, 1.0f) : 0.0f);
    width.setTarget (std::clamp (p.width, 0.0f, 1.0f));

    // Damping: in-loop low-pass from ~18 kHz (bright) down to ~1.2 kHz (dark).
    const auto nyquistSafe = static_cast<float> (sampleRate * 0.45);
    const auto cutoff = std::min (nyquistSafe, 18000.0f * std::pow (1200.0f / 18000.0f, std::clamp (p.damping + modeDampingShift[m], 0.0f, 1.0f)));
    for (auto& d : damping)
        d.setCutoff (cutoff, sampleRate);
    for (auto& d : lowSplit)
        d.setCutoff (lowSplitHz, sampleRate);

    if (firstUpdate)
    {
        for (auto& s : lineLength)
            s.snapToTarget();
        for (auto* s : { &predelaySamples, &mix, &width, &erLevel, &modAmount })
            s->snapToTarget();
        firstUpdate = false;
    }
}

void Reverb::updateLoopGains() noexcept
{
    // Per-line gain so every line decays by 60 dB in decaySeconds.
    const auto rt60Samples = params.decaySeconds * static_cast<float> (sampleRate);
    // Low damping: the band below ~250 Hz decays with a shorter RT60 (down to 30 %).
    const auto lowRt60Samples = rt60Samples * (1.0f - 0.7f * lowDampingAmount);
    for (std::size_t i = 0; i < numLines; ++i)
    {
        lineGain[i] = std::pow (10.0f, -3.0f * lineLength[i].getCurrent() / rt60Samples);
        lowGainRatio[i] = lowDampingAmount > 0.0f ? std::pow (10.0f, -3.0f * lineLength[i].getCurrent() / lowRt60Samples) / lineGain[i] : 1.0f;
    }
}

void Reverb::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = std::min (numChannels, 2);
    if (numChannels <= 0)
        return;

    if (mix.getTarget() == 0.0f && mix.getCurrent() < 1.0e-6f)
    {
        // Disabled: free the CPU and clear the tail once so it does not reappear later.
        mix.snapToTarget();
        if (! isIdle)
        {
            reset();
            isIdle = true;
        }
        return;
    }
    isIdle = false;

    updateLoopGains();

    const auto modDepth = modulationDepthSamplesAt48k * static_cast<float> (sampleRate / 48000.0);
    const auto modInc = modulationBaseHz / static_cast<float> (sampleRate);
    const auto householder = 2.0f / static_cast<float> (numLines);
    const auto outputScale = 1.0f / std::sqrt (static_cast<float> (numLines));
    const bool stereo = numChannels > 1;

    std::array<float, numLines> y {}, dampedOut {};

    for (int i = 0; i < numSamples; ++i)
    {
        const auto pd = predelaySamples.next();
        const auto m = mix.next();
        const auto w = width.next();
        const auto depthScale = modDepthScale.next() * modAmount.next();
        const auto er = erLevel.next();
        const auto rateScale = modRateScale.next();

        const auto inL = channels[0][i];
        const auto inR = stereo ? channels[1][i] : inL;

        // Pre-delay + diffusion.
        std::array<float, 2> diffused {};
        for (std::size_t ch = 0; ch < 2; ++ch)
        {
            auto& pre = predelay[ch];
            pre.push (ch == 0 ? inL : inR);
            auto x = pre.readLinear (pd);
            for (auto& ap : diffusers[ch])
                x = ap.process (x);
            diffused[ch] = x;
        }

        // Read the network.
        float sum = 0.0f;
        for (std::size_t l = 0; l < numLines; ++l)
        {
            const auto len = lineLength[l].next();
            modPhase[l] += modInc * rateScale * (1.0f + 0.13f * static_cast<float> (l));
            if (modPhase[l] >= 1.0f)
                modPhase[l] -= 1.0f;
            const auto mod = modDepth * depthScale * std::sin (twoPi * modPhase[l]);
            y[l] = lines[l].readLinear (len - 1.0f + mod);
            auto d = damping[l].process (y[l]);
            if (lowDampingAmount > 0.0f)
            {
                // Scale only the low band (below lowSplitHz) by the extra low-frequency loss.
                const auto lowBand = lowSplit[l].process (d);
                d += (lowGainRatio[l] - 1.0f) * lowBand;
            }
            dampedOut[l] = d;
            sum += lineGain[l] * d;
        }

        // Householder feedback: f = g*d - (2/N) * sum(g*d). Lossless, fully mixing.
        const auto reflect = householder * sum;
        float wetL = 0.0f, wetR = 0.0f;
        for (std::size_t l = 0; l < numLines; ++l)
        {
            const auto fb = lineGain[l] * dampedOut[l] - reflect;
            const auto in = inputSign[l] * diffused[l & 1u] * 0.5f;
            lines[l].push (fb + in);
            wetL += tapL[l] * y[l];
            wetR += tapR[l] * y[l];
        }
        wetL *= outputScale;
        wetR *= outputScale;

        // Room: discrete early reflections tapped after the pre-delay, ahead of the tail.
        if (er > 1.0e-4f)
        {
            const auto sizeScale = sizeToScale (params.size);
            float erL = 0.0f, erR = 0.0f;
            for (std::size_t k = 0; k < erMs.size(); ++k)
            {
                const auto tap = pd + erMs[k] * sizeScale * static_cast<float> (sampleRate * 0.001);
                erL += erGainL[k] * predelay[0].readLinear (tap);
                erR += erGainR[k] * predelay[stereo ? 1 : 0].readLinear (tap);
            }
            wetL += er * 0.7f * erL;
            wetR += er * 0.7f * erR;
        }

        // Width (mid/side).
        const auto mid = 0.5f * (wetL + wetR);
        const auto side = 0.5f * (wetL - wetR) * w;
        wetL = mid + side;
        wetR = mid - side;

        float dryGain, wetGain;
        equalPowerMix (m, dryGain, wetGain);

        if (stereo)
        {
            channels[0][i] = inL * dryGain + wetL * wetGain;
            channels[1][i] = inR * dryGain + wetR * wetGain;
        }
        else
        {
            channels[0][i] = inL * dryGain + mid * wetGain;
        }
    }
}
} // namespace sfx::dsp
