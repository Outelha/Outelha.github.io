// Cross-platform render regression (macOS port).
//
// Renders every built-in preset (factory + SHOBEATS Lab) and an "everything on" setting at
// 44.1 / 48 / 88.2 / 96 kHz through a fresh processor with a deterministic signal, reduces
// each render to a small fingerprint (RMS of 0.5 s windows, RMS of the first difference = a
// brightness measure, peak, reported latency) and compares it with
// tests/fixtures/render_baseline_0.8.json.
//
// The baseline was rendered by the Linux x86_64 build of commit 520e647 (the Windows release
// candidate's DSP). It is NOT a bit-exact comparison: std::sin/std::exp differ by an ulp or so
// between C libraries, and compilers may fuse multiply-adds differently on arm64 and x86_64.
// Feedback and modulated effects amplify such tiny differences into different sample values,
// but not into a different level or tone. The tolerances below are therefore set at the level
// of an audible change (see docs/MACOS_PORT_AUDIT.md, "Numerical tolerances").
//
// What still has to be exact on every platform: the latency, and the absence of NaN/Inf.
//
// To regenerate the baseline (only when a sound change is intended):
//   SFX_RENDER_BASELINE_OUT=/path/render_baseline_0.8.json shobeats_plugin_tests "[render-baseline]"
#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>

using sfx::ShobeatsAudioProcessor;

namespace
{
constexpr int blockSize = 512;
constexpr double seconds = 3.0;
constexpr double windowSeconds = 0.5;
constexpr double silentDb = -70.0;   // below this, both renders count as "silent"
constexpr double rmsToleranceDb = 0.75;
constexpr double peakToleranceDb = 1.5;
// With the Resampler on, brightness gets a wider tolerance. Its sample clock (float phase
// compared with 1.0) and its bit-depth quantiser (std::round) are hard decisions: an ulp of
// difference upstream moves a sample-and-hold instant or a quantisation step, which changes
// the aliasing/grain pattern (high-frequency content) but not the level. Measured on the
// "Echoed Arpeggio" Lab preset: builds differ by -28 dB with the Resampler on and by -106 dB
// with only the Resampler switched off.
constexpr double resamplerBrightnessToleranceDb = 4.0;

double toDb (double v) { return v > 1.0e-6 ? 20.0 * std::log10 (v) : -120.0; }

// Decaying chord restarted every second, a click every 250 ms, and a little deterministic
// noise (an integer LCG, identical on every platform), so every effect has something to work on.
void fillSignal (juce::AudioBuffer<float>& b, int offset, double sr, uint32_t& lcg)
{
    const float freqs[] = { 130.81f, 164.81f, 196.0f, 246.94f };
    const auto period = static_cast<int> (sr);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const auto n = offset + i;
        const auto t = static_cast<float> (n % period) / static_cast<float> (sr);
        float s = 0.0f;
        for (auto f : freqs)
            s += 0.12f * std::sin (juce::MathConstants<float>::twoPi * f * t) * std::exp (-2.5f * t);
        if (n % (period / 4) == 0)
            s += 0.5f;
        lcg = lcg * 1664525u + 1013904223u;
        s += 0.01f * (static_cast<float> (lcg >> 8) / 8388608.0f - 1.0f);
        b.setSample (0, i, s);
        b.setSample (1, i, 0.8f * s);
    }
}

struct Fingerprint
{
    juce::Array<double> rms[2], diff[2];
    double peak = 0.0;
    int latency = 0;
    bool finite = true;
    bool resampler = false;

    juce::var toVar() const
    {
        auto* o = new juce::DynamicObject();
        for (int ch = 0; ch < 2; ++ch)
        {
            juce::Array<juce::var> r, d;
            for (auto v : rms[ch]) r.add (std::round (v * 1000.0) / 1000.0);
            for (auto v : diff[ch]) d.add (std::round (v * 1000.0) / 1000.0);
            o->setProperty ("rms" + juce::String (ch), r);
            o->setProperty ("diff" + juce::String (ch), d);
        }
        o->setProperty ("peak", std::round (peak * 1000.0) / 1000.0);
        o->setProperty ("latency", latency);
        return juce::var (o);
    }
};

void setParam (ShobeatsAudioProcessor& p, const juce::String& id, float value)
{
    if (auto* param = p.getState().getParameter (id))
        param->setValueNotifyingHost (param->convertTo0to1 (value));
}

// preset < 0: the "everything on" setting (every pedal on, Pitch +7 st, EQ and Width on).
Fingerprint render (int preset, double sr)
{
    ShobeatsAudioProcessor p;
    Fingerprint f;
    if (preset >= 0)
    {
        const auto& ps = p.getPresetManager().getPresets()[static_cast<size_t> (preset)];
        ps.applyTo (p.getState(), p.getChainOrder());
    }
    else
    {
        for (auto* param : p.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
                if (ranged->getParameterID().endsWith ("Enabled"))
                    ranged->setValueNotifyingHost (1.0f);
        setParam (p, "pitchSemitones", 7.0f);
        setParam (p, "pitchMix", 1.0f);
    }
    if (auto* rs = p.getState().getRawParameterValue ("rsEnabled"))
        f.resampler = rs->load() > 0.5f;
    p.setFallbackBpm (120.0);
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::stereo());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    p.setBusesLayout (layout);
    p.setRateAndBufferSizeDetails (sr, blockSize);
    p.prepareToPlay (sr, blockSize);

    f.latency = p.getLatencySamples();
    const auto total = static_cast<int> (sr * seconds);
    const auto window = static_cast<int> (sr * windowSeconds);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    uint32_t lcg = 12345u;
    double sum[2] {}, sumDiff[2] {};
    float last[2] {};
    int inWindow = 0;
    for (int pos = 0; pos < total; pos += blockSize)
    {
        fillSignal (buffer, pos, sr, lcg);
        p.processBlock (buffer, midi);
        const auto n = std::min (blockSize, total - pos);
        for (int i = 0; i < n; ++i)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto x = buffer.getSample (ch, i);
                if (! std::isfinite (x))
                    f.finite = false;
                const auto d = static_cast<double> (x - last[ch]);
                last[ch] = x;
                sum[ch] += static_cast<double> (x) * x;
                sumDiff[ch] += d * d;
                f.peak = std::max (f.peak, static_cast<double> (std::abs (x)));
            }
            if (++inWindow == window)
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    f.rms[ch].add (toDb (std::sqrt (sum[ch] / window)));
                    f.diff[ch].add (toDb (std::sqrt (sumDiff[ch] / window)));
                    sum[ch] = sumDiff[ch] = 0.0;
                }
                inWindow = 0;
            }
        }
    }
    f.peak = toDb (f.peak);
    p.releaseResources();
    return f;
}

struct Case
{
    juce::String key;
    int preset;
    double sr;
};

juce::Array<Case> allCases()
{
    juce::Array<Case> cases;
    int count = 0;
    {
        ShobeatsAudioProcessor probe;
        count = probe.getPresetManager().getNumBuiltInPresets();
    }
    for (auto sr : { 44100.0, 48000.0, 88200.0, 96000.0 })
        cases.add ({ "all-on@" + juce::String (static_cast<int> (sr)), -1, sr });
    for (int i = 0; i < count; ++i)
        cases.add ({ "preset" + juce::String (i).paddedLeft ('0', 3) + "@48000", i, 48000.0 });
    return cases;
}

struct Deviation
{
    double worst = 0.0;
    juce::String where;
    void note (double d, const juce::String& w)
    {
        if (d > worst) { worst = d; where = w; }
    }
};

// True when the two levels match within tolerance (both near silence also counts as a match).
bool levelsMatch (double a, double b, double tol, Deviation& dev, const juce::String& where)
{
    if (a < silentDb && b < silentDb)
        return true;
    const auto d = std::abs (a - b);
    dev.note (d, where);
    return d <= tol;
}
} // namespace

TEST_CASE ("Render baseline: every preset and sample rate matches the 0.8 reference within audible-change tolerances", "[render-baseline]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    const auto cases = allCases();
    REQUIRE (cases.size() > 4);

    if (const auto* out = std::getenv ("SFX_RENDER_BASELINE_OUT"))
    {
        auto* root = new juce::DynamicObject();
        root->setProperty ("note", "SHOBEATS FX 0.8 render fingerprints. Regenerate only for an intended sound change.");
        auto* entries = new juce::DynamicObject();
        for (const auto& c : cases)
        {
            const auto f = render (c.preset, c.sr);
            REQUIRE (f.finite);
            entries->setProperty (c.key, f.toVar());
        }
        root->setProperty ("cases", juce::var (entries));
        REQUIRE (juce::File (juce::String::fromUTF8 (out)).replaceWithText (juce::JSON::toString (juce::var (root))));
        std::printf ("render baseline written to %s (%d cases)\n", out, cases.size());
        return;
    }

    const auto baselineFile = juce::File (SFX_TEST_FIXTURE_DIR).getChildFile ("render_baseline_0.8.json");
    REQUIRE (baselineFile.existsAsFile());
    const auto baseline = juce::JSON::parse (baselineFile);
    const auto* stored = baseline["cases"].getDynamicObject();
    REQUIRE (stored != nullptr);
    REQUIRE (stored->getProperties().size() == cases.size());

    Deviation rmsDev, diffDev, rsDiffDev, peakDev;
    int failures = 0;
    juce::StringArray report;
    for (const auto& c : cases)
    {
        INFO ("case " << c.key);
        const auto f = render (c.preset, c.sr);
        const auto ref = stored->getProperty (c.key);
        REQUIRE (ref.isObject());
        CHECK (f.finite);
        CHECK (f.latency == static_cast<int> (ref["latency"]));

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* r = ref[juce::Identifier ("rms" + juce::String (ch))].getArray();
            const auto* d = ref[juce::Identifier ("diff" + juce::String (ch))].getArray();
            REQUIRE (r != nullptr);
            REQUIRE (d != nullptr);
            REQUIRE (r->size() == f.rms[ch].size());
            for (int w = 0; w < r->size(); ++w)
            {
                const auto where = c.key + " ch" + juce::String (ch) + " window " + juce::String (w);
                const bool okR = levelsMatch (f.rms[ch][w], (*r)[w], rmsToleranceDb, rmsDev, where);
                const bool okD = levelsMatch (f.diff[ch][w], (*d)[w], f.resampler ? resamplerBrightnessToleranceDb : rmsToleranceDb,
                                              f.resampler ? rsDiffDev : diffDev, where);
                if (! okR || ! okD)
                {
                    ++failures;
                    report.add (where + ": rms " + juce::String (f.rms[ch][w], 2) + " vs " + juce::String (static_cast<double> ((*r)[w]), 2)
                                + " dB, brightness " + juce::String (f.diff[ch][w], 2) + " vs " + juce::String (static_cast<double> ((*d)[w]), 2) + " dB");
                }
            }
        }
        if (! levelsMatch (f.peak, ref["peak"], peakToleranceDb, peakDev, c.key + " peak"))
        {
            ++failures;
            report.add (c.key + ": peak " + juce::String (f.peak, 2) + " vs " + juce::String (static_cast<double> (ref["peak"]), 2) + " dB");
        }
    }
    // Printed in every CI log, so architecture-dependent differences are documented by the run itself.
    std::printf ("render baseline: %d cases, worst window RMS deviation %.4f dB (%s), worst brightness deviation %.4f dB (%s), "
                 "with Resampler on %.4f dB (%s), worst peak deviation %.4f dB (%s)\n",
                 cases.size(), rmsDev.worst, rmsDev.where.toRawUTF8(), diffDev.worst, diffDev.where.toRawUTF8(),
                 rsDiffDev.worst, rsDiffDev.where.toRawUTF8(), peakDev.worst, peakDev.where.toRawUTF8());
    for (const auto& line : report)
        std::printf ("render baseline mismatch: %s\n", line.toRawUTF8());
    INFO (report.joinIntoString ("\n"));
    CHECK (failures == 0);
}
