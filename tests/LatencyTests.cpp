// Latency reporting (0.8 release candidate): the delay the plugin really applies must equal
// the latency it reports to the host, with Pitch off and on, at every supported sample rate,
// while bypassed, after reordering the chain and when rendering offline.
#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <random>

using sfx::ShobeatsAudioProcessor;

namespace
{
struct Fixture
{
    juce::ScopedJuceInitialiser_GUI juce;
};

void prepare (ShobeatsAudioProcessor& p, double sr, int block = 512)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::stereo());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    REQUIRE (p.setBusesLayout (layout));
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
}

void setParam (ShobeatsAudioProcessor& p, const char* id, float value)
{
    auto* param = p.getState().getParameter (id);
    REQUIRE (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

// Every pedal off: only the always-on oversampler (and Pitch, when on) shape the signal.
void allPedalsOff (ShobeatsAudioProcessor& p)
{
    for (auto* id : { "satEnabled", "rsEnabled", "tapeEnabled", "chorusEnabled", "tremEnabled",
                      "revEnabled", "delayEnabled", "reverbEnabled", "eqEnabled", "widthEnabled" })
        if (p.getState().getParameter (id) != nullptr)
            setParam (p, id, 0.0f);
}

void pitchAtUnity (ShobeatsAudioProcessor& p, bool on)
{
    setParam (p, "pitchSemitones", 0.0f);
    setParam (p, "pitchFine", 0.0f);
    setParam (p, "pitchMix", 1.0f);
    setParam (p, "pitchEnabled", on ? 1.0f : 0.0f);
}

// Band-limited noise (one-pole low-pass), the same on both channels.
std::vector<float> noise (int n, unsigned seed = 7)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    std::vector<float> v (static_cast<size_t> (n));
    float lp = 0.0f;
    for (auto& x : v)
    {
        lp += 0.25f * (u (rng) - lp);
        x = 0.4f * lp;
    }
    return v;
}

std::vector<float> run (ShobeatsAudioProcessor& p, const std::vector<float>& in, int block, bool bypassed = false)
{
    std::vector<float> out (in.size());
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    for (size_t start = 0; start < in.size(); start += static_cast<size_t> (block))
    {
        const auto len = static_cast<int> (std::min (static_cast<size_t> (block), in.size() - start));
        buffer.setSize (2, len, false, false, true);
        for (int i = 0; i < len; ++i)
            for (int ch = 0; ch < 2; ++ch)
                buffer.setSample (ch, i, in[start + static_cast<size_t> (i)]);
        if (bypassed)
            p.processBlockBypassed (buffer, midi);
        else
            p.processBlock (buffer, midi);
        for (int i = 0; i < len; ++i)
            out[start + static_cast<size_t> (i)] = buffer.getSample (0, i);
    }
    return out;
}

// Lag (in samples) at which the output best matches the input.
int measuredLag (const std::vector<float>& in, const std::vector<float>& out, int maxLag)
{
    int best = 0;
    double bestValue = -1.0;
    const auto n = static_cast<int> (in.size());
    for (int lag = 0; lag <= maxLag; ++lag)
    {
        double acc = 0.0;
        for (int i = maxLag; i < n; ++i)
            acc += static_cast<double> (in[static_cast<size_t> (i - lag)]) * out[static_cast<size_t> (i)];
        if (acc > bestValue)
        {
            bestValue = acc;
            best = lag;
        }
    }
    return best;
}

// Settles any pending transition (fade out, switch, fade in) with silence.
void settle (ShobeatsAudioProcessor& p, double sr)
{
    run (p, std::vector<float> (static_cast<size_t> (sr * 0.2), 0.0f), 256);
}

int lagNow (ShobeatsAudioProcessor& p, double sr, bool bypassed = false)
{
    const auto maxLag = static_cast<int> (sr * 0.03);
    const auto in = noise (maxLag + 8192);
    return measuredLag (in, run (p, in, 512, bypassed), maxLag);
}

constexpr double rates[] { 44100.0, 48000.0, 88200.0, 96000.0 };
} // namespace

TEST_CASE_METHOD (Fixture, "Latency: the reported latency equals the measured delay with Pitch off and on at every sample rate", "[latency]")
{
    for (const auto sr : rates)
    {
        INFO ("sample rate " << sr);
        ShobeatsAudioProcessor p;
        allPedalsOff (p);
        pitchAtUnity (p, false);
        prepare (p, sr);

        const auto base = p.getBaseLatencySamples();
        const auto pitchDelay = p.getPitchLatencySamples();
        CHECK (pitchDelay == sfx::dsp::PitchShifter::latencyFor (sr));
        CHECK (std::abs (pitchDelay - static_cast<int> (std::lround (0.023 * sr))) <= 3); // ~23 ms

        // Pitch off: only the oversampler. 0.7 sessions keep exactly the 0.7 latency.
        CHECK (p.getLatencySamples() == base);
        CHECK (std::abs (lagNow (p, sr) - base) <= 1);

        // Pitch on: the host is told about the extra delay and the audio matches it.
        pitchAtUnity (p, true);
        p.updateReportedLatency();
        CHECK (p.getLatencySamples() == base + pitchDelay);
        settle (p, sr);
        CHECK (p.getProcessingLatencySamples() == base + pitchDelay);
        CHECK (std::abs (lagNow (p, sr) - (base + pitchDelay)) <= 1);

        // And back off.
        pitchAtUnity (p, false);
        p.updateReportedLatency();
        settle (p, sr);
        CHECK (p.getLatencySamples() == base);
        CHECK (std::abs (lagNow (p, sr) - base) <= 1);
    }
}

TEST_CASE_METHOD (Fixture, "Latency: Pitch dry/wet and the global dry/wet stay time-aligned", "[latency]")
{
    const double sr = 48000.0;
    // {semitones, pitch mix}: at 0 st the wet is a pure delay, so dry and wet must coincide;
    // with a shift the wet grains spread around the latency, so only the dry part is checked.
    for (const auto [semitones, pitchMix] : { std::pair { 0.0f, 0.5f }, std::pair { 7.0f, 0.0f }, std::pair { -12.0f, 0.0f } })
    {
        INFO ("semitones " << semitones << ", pitch mix " << pitchMix);
        ShobeatsAudioProcessor p;
        allPedalsOff (p);
        pitchAtUnity (p, true);
        setParam (p, "pitchSemitones", semitones);
        setParam (p, "pitchMix", pitchMix);
        setParam (p, "globalMix", 0.5f);
        prepare (p, sr);
        const auto total = p.getLatencySamples();
        REQUIRE (total == p.getBaseLatencySamples() + p.getPitchLatencySamples());
        settle (p, sr);

        // A click: nothing may arrive before the reported latency (before the fix the global
        // dry came about 23 ms early) and everything dry arrives on it.
        std::vector<float> in (static_cast<size_t> (sr * 0.3), 0.0f);
        const size_t at = 1000;
        in[at] = 1.0f;
        const auto out = run (p, in, 512);
        float early = 0.0f, onTime = 0.0f, late = 0.0f;
        const auto t = at + static_cast<size_t> (total);
        for (size_t i = at; i < t - 12; ++i)
            early = std::max (early, std::abs (out[i]));
        for (size_t i = t - 12; i < t + 12; ++i)
            onTime = std::max (onTime, std::abs (out[i]));
        for (size_t i = t + 40; i < t + 3000; ++i)
            late = std::max (late, std::abs (out[i]));
        CHECK (early < 1.0e-4f);
        CHECK (onTime > 0.3f);
        CHECK (late < 0.02f); // only the oversampler's filter ringing; a second copy would be > 0.25
    }
}

TEST_CASE_METHOD (Fixture, "Latency: host bypass delays by the reported latency, with Pitch on and off", "[latency]")
{
    for (const auto sr : { 44100.0, 96000.0 })
    {
        INFO ("sample rate " << sr);
        ShobeatsAudioProcessor p;
        allPedalsOff (p);
        pitchAtUnity (p, true);
        prepare (p, sr);
        CHECK (lagNow (p, sr, true) == p.getLatencySamples());

        pitchAtUnity (p, false);
        p.updateReportedLatency();
        CHECK (lagNow (p, sr, true) == p.getLatencySamples());
        CHECK (p.getLatencySamples() == p.getBaseLatencySamples());
    }
}

TEST_CASE_METHOD (Fixture, "Latency: switching Pitch on and off while audio plays is click-free and keeps the level", "[latency]")
{
    const double sr = 48000.0;
    for (const int block : { 32, 512, 2048 })
    {
        INFO ("block " << block);
        ShobeatsAudioProcessor p;
        allPedalsOff (p);
        pitchAtUnity (p, false);
        prepare (p, sr, block);

        // Steady 220 Hz sine; toggle Pitch several times mid-stream.
        const auto seconds = 2.0;
        // Whole blocks only, so every block reads inside the input.
        const auto blocks = static_cast<size_t> (sr * seconds) / static_cast<size_t> (block);
        std::vector<float> in (blocks * static_cast<size_t> (block));
        for (size_t i = 0; i < in.size(); ++i)
            in[i] = 0.3f * std::sin (juce::MathConstants<float>::twoPi * 220.0f * static_cast<float> (i) / static_cast<float> (sr));

        std::vector<float> out;
        juce::AudioBuffer<float> buffer (2, block);
        juce::MidiBuffer midi;
        for (size_t start = 0; start < in.size(); start += static_cast<size_t> (block))
        {
            const auto t = static_cast<double> (start) / sr;
            const bool on = (t >= 0.4 && t < 0.9) || t >= 1.4;
            if ((p.getState().getRawParameterValue ("pitchEnabled")->load() > 0.5f) != on)
            {
                setParam (p, "pitchEnabled", on ? 1.0f : 0.0f);
                p.updateReportedLatency();
            }
            for (int i = 0; i < block; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    buffer.setSample (ch, i, in[start + static_cast<size_t> (i)]);
            p.processBlock (buffer, midi);
            for (int i = 0; i < block; ++i)
                out.push_back (buffer.getSample (0, i));
        }

        // A sine's largest step is 2*pi*f/sr*A (about 0.0086). A click or a timing jump
        // shows up as a much larger step.
        float maxStep = 0.0f;
        for (size_t i = 1; i < out.size(); ++i)
            maxStep = std::max (maxStep, std::abs (out[i] - out[i - 1]));
        CHECK (maxStep < 0.012f);

        // Level after each switch has settled equals the level before (Pitch at 0 st).
        auto rms = [&] (double from, double to)
        {
            double acc = 0.0;
            const auto a = static_cast<size_t> (from * sr), b = static_cast<size_t> (to * sr);
            for (auto i = a; i < b; ++i)
                acc += static_cast<double> (out[i]) * out[i];
            return std::sqrt (acc / static_cast<double> (b - a));
        };
        const auto off = rms (0.2, 0.38), onLevel = rms (0.6, 0.88), offAgain = rms (1.1, 1.38), onAgain = rms (1.6, 1.95);
        CHECK (std::abs (20.0 * std::log10 (onLevel / off)) < 0.2);
        CHECK (std::abs (20.0 * std::log10 (offAgain / off)) < 0.2);
        CHECK (std::abs (20.0 * std::log10 (onAgain / off)) < 0.2);
    }
}

TEST_CASE_METHOD (Fixture, "Latency: reordering the chain with Pitch on keeps the latency and the alignment", "[latency]")
{
    const double sr = 48000.0;
    ShobeatsAudioProcessor p;
    allPedalsOff (p);
    pitchAtUnity (p, true);
    prepare (p, sr);
    const auto before = p.getLatencySamples();

    auto order = p.getChainOrder().get();
    std::reverse (order.begin(), order.end());
    p.getChainOrder().set (order);
    settle (p, sr);
    p.updateReportedLatency();

    CHECK (p.getLatencySamples() == before);
    CHECK (std::abs (lagNow (p, sr) - before) <= 1);
}

TEST_CASE_METHOD (Fixture, "Latency: offline rendering matches real time, and a session saved with Pitch on reports it before the first block", "[latency]")
{
    const double sr = 44100.0;
    juce::MemoryBlock saved;
    {
        ShobeatsAudioProcessor p;
        allPedalsOff (p);
        setParam (p, "delayEnabled", 1.0f);
        pitchAtUnity (p, true);
        setParam (p, "pitchSemitones", -5.0f);
        p.getStateInformation (saved);
    }

    auto renderFresh = [&] (bool offline)
    {
        ShobeatsAudioProcessor p;
        p.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
        p.setNonRealtime (offline);
        prepare (p, sr);
        // The host compensates from the very first block of an export.
        CHECK (p.getLatencySamples() == p.getBaseLatencySamples() + p.getPitchLatencySamples());
        CHECK (p.getProcessingLatencySamples() == p.getLatencySamples());
        return run (p, noise (static_cast<int> (sr)), 512);
    };
    const auto realtime = renderFresh (false);
    const auto offline = renderFresh (true);
    CHECK (realtime == offline);
}

TEST_CASE_METHOD (Fixture, "Latency: loading a state with Pitch on after prepare updates the reported latency at once", "[latency]")
{
    juce::MemoryBlock withPitch;
    {
        ShobeatsAudioProcessor src;
        pitchAtUnity (src, true);
        src.getStateInformation (withPitch);
    }
    ShobeatsAudioProcessor p;
    prepare (p, 48000.0);
    REQUIRE (p.getLatencySamples() == p.getBaseLatencySamples());
    p.setStateInformation (withPitch.getData(), static_cast<int> (withPitch.getSize()));
    CHECK (p.getLatencySamples() == p.getBaseLatencySamples() + p.getPitchLatencySamples());
}
