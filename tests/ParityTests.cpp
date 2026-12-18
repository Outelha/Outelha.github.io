// Tests for the 0.8 DSP additions: stability of the new feedback paths, exact bypass at the
// default values, EQ response, stereo width / mono compatibility, pitch ratio, LFO
// determinism and sync, and every new module at 44.1 / 48 / 88.2 / 96 kHz.
#include "DspTestUtils.h"
#include "dsp/Chorus.h"
#include "dsp/Delay.h"
#include "dsp/Modulation.h"
#include "dsp/Resampler.h"
#include "dsp/Reverb.h"
#include "dsp/Reverse.h"
#include "dsp/Saturation.h"
#include "dsp/Tape.h"
#include "dsp/Utility.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace sfx;
using namespace sfx::test;

namespace
{
template <typename Module, typename Params>
Module makeAt (const Params& p, double sr)
{
    Module m;
    m.prepare (sr, 2);
    m.setParameters (p);
    m.reset();
    return m;
}

template <typename Module, typename Params>
Module makeAt (const Params& p, double sr, double bpm)
{
    Module m;
    m.prepare (sr, 2);
    m.setParameters (p, bpm);
    m.reset();
    return m;
}

StereoBuffer burstThenSilence (std::size_t n, std::size_t burst, float amp, unsigned seed = 7)
{
    StereoBuffer b (n);
    const auto nl = noise (burst, amp, seed), nr = noise (burst, amp, seed + 1);
    std::copy (nl.begin(), nl.end(), b.left.begin());
    std::copy (nr.begin(), nr.end(), b.right.begin());
    return b;
}

bool finiteAndBelow (const StereoBuffer& b, float limit)
{
    return allFinite (b.left) && allFinite (b.right) && peak (b.left) < limit && peak (b.right) < limit;
}
} // namespace

//==============================================================================
// Feedback stability.

TEST_CASE ("Delay 0.8: maximum feedback with full drive stays bounded in every character", "[parity][delay]")
{
    for (auto mode : { dsp::Delay::Mode::digital, dsp::Delay::Mode::tape, dsp::Delay::Mode::analog })
    {
        dsp::Delay::Parameters p;
        p.sync = false;
        p.timeMs = 30.0f;
        p.feedback = 0.9f;
        p.lowCutHz = 20.0f;
        p.highCutHz = 20000.0f;
        p.mix = 1.0f;
        p.mode = mode;
        p.drive = 1.0f;
        p.modDepth = 1.0f;
        p.modRateHz = 8.0f;
        auto d = makeAt<dsp::Delay> (p, sampleRate, 120.0);
        StereoBuffer buf (static_cast<std::size_t> (10 * sampleRate));
        buf.left = noise (buf.size(), 1.0f, 3);
        buf.right = noise (buf.size(), 1.0f, 4);
        processInBlocks (d, buf);
        CHECK (finiteAndBelow (buf, 4.0f));
    }
}

TEST_CASE ("Delay 0.8: freeze holds the loop without growing and mutes new input", "[parity][delay]")
{
    dsp::Delay::Parameters p;
    p.sync = false;
    p.timeMs = 200.0f;
    p.feedback = 0.5f;
    p.mix = 1.0f;
    p.lowCutHz = 20.0f;
    p.highCutHz = 20000.0f;
    auto d = makeAt<dsp::Delay> (p, sampleRate, 120.0);

    const auto n = static_cast<std::size_t> (sampleRate);
    StereoBuffer fill (n);
    fill.left = noise (n, 0.5f, 11);
    fill.right = noise (n, 0.5f, 12);
    processInBlocks (d, fill);

    p.freeze = true;
    d.setParameters (p, 120.0);
    StereoBuffer settle (n / 2);
    processInBlocks (d, settle);

    // 8 seconds frozen with loud new input: the input must not enter, the loop must not grow.
    StereoBuffer held (static_cast<std::size_t> (8 * sampleRate));
    held.left = noise (held.size(), 1.0f, 13);
    held.right = noise (held.size(), 1.0f, 14);
    processInBlocks (d, held);
    REQUIRE (allFinite (held.left));
    const auto first = rms (held.left, 0, n);
    const auto last = rms (held.left, held.size() - n, held.size());
    CHECK (first > 1.0e-3);                 // something is held
    CHECK (last <= first * 1.05 + 1.0e-6);  // and it does not grow
    CHECK (peak (held.left) < 2.5f);
}

TEST_CASE ("Reverse 0.8: maximum feedback with filters stays bounded and finite", "[parity][reverse]")
{
    dsp::Reverse::Parameters p;
    p.sync = false;
    p.timeMs = 120.0f;
    p.feedback = dsp::Reverse::maxFeedback;
    p.lowCutHz = 300.0f;
    p.highCutHz = 3000.0f;
    p.mix = 1.0f;
    auto r = makeAt<dsp::Reverse> (p, sampleRate, 120.0);
    StereoBuffer buf (static_cast<std::size_t> (10 * sampleRate));
    buf.left = noise (buf.size(), 1.0f, 21);
    buf.right = noise (buf.size(), 1.0f, 22);
    processInBlocks (r, buf);
    CHECK (finiteAndBelow (buf, 6.0f));
}

TEST_CASE ("Reverse 0.8: feedback repeats decay to silence", "[parity][reverse]")
{
    dsp::Reverse::Parameters p;
    p.sync = false;
    p.timeMs = 100.0f;
    p.feedback = 0.6f;
    p.mix = 1.0f;
    auto r = makeAt<dsp::Reverse> (p, sampleRate, 120.0);
    auto buf = burstThenSilence (static_cast<std::size_t> (6 * sampleRate), 2400, 0.8f);
    processInBlocks (r, buf);
    CHECK (allFinite (buf.left));
    CHECK (rms (buf.left, buf.size() - 24000, buf.size()) < 1.0e-3);
}

TEST_CASE ("Reverse 0.8: low/high cut remove energy outside the band", "[parity][reverse]")
{
    auto measure = [] (float lowCut, float highCut, float toneHz) {
        dsp::Reverse::Parameters p;
        p.sync = false;
        p.timeMs = 200.0f;
        p.mix = 1.0f;
        p.lowCutHz = lowCut;
        p.highCutHz = highCut;
        auto r = makeAt<dsp::Reverse> (p, sampleRate, 120.0);
        StereoBuffer buf (static_cast<std::size_t> (2 * sampleRate));
        buf.left = buf.right = sine (buf.size(), toneHz, 0.3f);
        processInBlocks (r, buf);
        return rms (buf.left, buf.size() / 2, buf.size());
    };
    CHECK (measure (1000.0f, 20000.0f, 100.0f) < 0.2 * measure (20.0f, 20000.0f, 100.0f));
    CHECK (measure (20.0f, 1000.0f, 8000.0f) < 0.2 * measure (20.0f, 20000.0f, 8000.0f));
}

TEST_CASE ("Tape and Chorus 0.8: extreme new controls stay finite and bounded", "[parity][tape][chorus]")
{
    dsp::Tape::Parameters t;
    t.wow = 1.0f;
    t.flutter = 1.0f;
    t.wowRateHz = dsp::Tape::maxWowRateHz;
    t.flutterRateHz = dsp::Tape::maxFlutterRateHz;
    t.scrape = 1.0f;
    t.flux = 1.0f;
    t.lowCutHz = dsp::Tape::maxLowCutHz;
    t.driveDb = 24.0f;
    auto tape = makeAt<dsp::Tape> (t, sampleRate);
    tape.setMovement ({ 1.0f, 1.0f });
    StereoBuffer a (static_cast<std::size_t> (4 * sampleRate));
    a.left = noise (a.size(), 1.0f, 31);
    a.right = noise (a.size(), 1.0f, 32);
    processInBlocks (tape, a);
    CHECK (finiteAndBelow (a, 4.0f));

    dsp::Chorus::Parameters c;
    c.waveform = dsp::Chorus::Waveform::triangle;
    c.drive = 1.0f;
    c.feedback = 0.9f;
    c.depth = 1.0f;
    c.mix = 1.0f;
    auto chorus = makeAt<dsp::Chorus> (c, sampleRate);
    StereoBuffer b (static_cast<std::size_t> (4 * sampleRate));
    b.left = noise (b.size(), 1.0f, 33);
    b.right = noise (b.size(), 1.0f, 34);
    processInBlocks (chorus, b);
    CHECK (finiteAndBelow (b, 4.0f));
}

TEST_CASE ("Reverb 0.8: every character with full low damping and modulation decays", "[parity][reverb]")
{
    for (auto mode : { dsp::Reverb::Mode::classic, dsp::Reverb::Mode::room, dsp::Reverb::Mode::plate })
    {
        dsp::Reverb::Parameters p;
        p.mode = mode;
        p.decaySeconds = 3.0f;
        p.lowDamping = 1.0f;
        p.modulation = 1.0f;
        p.mix = 1.0f;
        auto r = makeAt<dsp::Reverb> (p, sampleRate);
        auto buf = burstThenSilence (static_cast<std::size_t> (12 * sampleRate), 4800, 0.8f);
        processInBlocks (r, buf);
        CHECK (allFinite (buf.left));
        CHECK (peak (buf.left) < 2.0f);
        CHECK (rms (buf.left, buf.size() - 48000, buf.size()) < 2.0e-3);
    }
}

//==============================================================================
// Saturation focus: emphasis and de-emphasis are exact inverses, so a quiet (linear)
// signal is unchanged whatever the focus settings are.
TEST_CASE ("Saturation 0.8: focus leaves the clean small-signal response flat", "[parity][saturation]")
{
    auto render = [] (float focus) {
        dsp::Saturation::Parameters p;
        p.driveDb = 0.0f;
        p.focus = focus;
        p.focusHz = 2000.0f;
        p.focusBandwidth = 1.0f;
        auto s = makeAt<dsp::Saturation> (p, sampleRate);
        StereoBuffer buf (24000);
        buf.left = buf.right = noise (buf.size(), 1.0e-3f, 41);
        processInBlocks (s, buf);
        return buf.left;
    };
    const auto off = render (0.0f), on = render (1.0f);
    const auto level = rms (off, 4800, off.size());
    std::vector<float> diff (off.size());
    for (std::size_t i = 0; i < off.size(); ++i)
        diff[i] = on[i] - off[i];
    CHECK (rms (diff, 4800, diff.size()) < 0.05 * level); // within -26 dB
}

TEST_CASE ("Saturation 0.8: focus concentrates distortion in the chosen band", "[parity][saturation]")
{
    // Harmonics of a 200 Hz tone: focusing on 200 Hz drives that band harder.
    auto thirdHarmonic = [] (float focus) {
        dsp::Saturation::Parameters p;
        p.driveDb = 6.0f;
        p.focus = focus;
        p.focusHz = 200.0f;
        auto s = makeAt<dsp::Saturation> (p, sampleRate);
        StereoBuffer buf (48000);
        buf.left = buf.right = sine (buf.size(), 200.0f, 0.1f);
        processInBlocks (s, buf);
        return toneAmplitude (buf.left, 600.0, 24000, 24000);
    };
    CHECK (thirdHarmonic (1.0f) > 2.0 * thirdHarmonic (0.0f));
}

//==============================================================================
// Default values are bit-exact bypasses for the new modules.
TEST_CASE ("Pitch, EQ and Width: disabled modules are bit-exact", "[parity][utility]")
{
    StereoBuffer ref (16384);
    ref.left = noise (ref.size(), 0.5f, 51);
    ref.right = noise (ref.size(), 0.5f, 52);

    {
        auto m = makeAt<dsp::PitchShifter> (dsp::PitchShifter::Parameters {}, sampleRate);
        auto b = ref;
        processInBlocks (m, b);
        CHECK (b.left == ref.left);
        CHECK (b.right == ref.right);
    }
    {
        dsp::Equalizer::Parameters p;
        p.lowGainDb = 6.0f; // gains are ignored while the module is off
        auto m = makeAt<dsp::Equalizer> (p, sampleRate);
        auto b = ref;
        processInBlocks (m, b);
        CHECK (b.left == ref.left);
    }
    {
        dsp::StereoWidth::Parameters p;
        p.width = 0.0f;
        auto m = makeAt<dsp::StereoWidth> (p, sampleRate);
        auto b = ref;
        processInBlocks (m, b);
        CHECK (b.left == ref.left);
        CHECK (b.right == ref.right);
    }
}

TEST_CASE ("EQ: measured response matches magnitudeDb() within 0.5 dB", "[parity][eq]")
{
    dsp::Equalizer::Parameters p;
    p.enabled = true;
    p.lowHz = 150.0f;
    p.lowGainDb = 9.0f;
    p.midHz = 1200.0f;
    p.midGainDb = -10.0f;
    p.midQ = 2.0f;
    p.highHz = 6000.0f;
    p.highGainDb = 6.0f;
    for (float hz : { 50.0f, 300.0f, 1200.0f, 3000.0f, 12000.0f })
    {
        auto eq = makeAt<dsp::Equalizer> (p, sampleRate);
        StereoBuffer buf (48000);
        buf.left = buf.right = sine (buf.size(), hz, 0.1f);
        processInBlocks (eq, buf);
        const auto measuredDb = 20.0 * std::log10 (toneAmplitude (buf.left, hz, 24000, 24000) / 0.1);
        CHECK (measuredDb == Catch::Approx (dsp::Equalizer::magnitudeDb (p, hz, sampleRate)).margin (0.5));
    }
}

TEST_CASE ("Width: the mono fold-down is preserved up to width 1 and never boosted above", "[parity][width]")
{
    StereoBuffer ref (24000);
    ref.left = noise (ref.size(), 0.5f, 61);
    ref.right = noise (ref.size(), 0.5f, 62);
    for (float w : { 0.0f, 0.5f, 1.0f, 1.5f, 2.0f })
    {
        dsp::StereoWidth::Parameters p;
        p.enabled = true;
        p.width = w;
        auto m = makeAt<dsp::StereoWidth> (p, sampleRate);
        auto b = ref;
        processInBlocks (m, b);
        std::vector<float> monoIn (ref.size()), monoOut (ref.size());
        for (std::size_t i = 0; i < ref.size(); ++i)
        {
            monoIn[i] = ref.left[i] + ref.right[i];
            monoOut[i] = b.left[i] + b.right[i];
        }
        const auto ratio = rms (monoOut, 4800, ref.size()) / rms (monoIn, 4800, ref.size());
        if (w <= 1.0f)
            CHECK (ratio == Catch::Approx (1.0).margin (1.0e-3));
        else
            CHECK (ratio <= 1.0 + 1.0e-3);
        if (w == 0.0f)
            CHECK (maxAbsDiff (b.left, b.right) < 1.0e-6);
        CHECK (dsp::StereoAnalysis::correlation (b.left.data() + 4800, b.right.data() + 4800, 19200) >= (w == 0.0f ? 0.999f : -1.0f));
    }
}

TEST_CASE ("Width: mono bass removes the side signal below the split", "[parity][width]")
{
    dsp::StereoWidth::Parameters p;
    p.enabled = true;
    p.width = 1.0f;
    p.monoBassHz = 200.0f;
    auto m = makeAt<dsp::StereoWidth> (p, sampleRate);
    StereoBuffer b (48000);
    b.left = sine (b.size(), 50.0f, 0.3f);
    for (std::size_t i = 0; i < b.size(); ++i)
        b.right[i] = -b.left[i]; // pure side signal
    processInBlocks (m, b);
    CHECK (rms (b.left, 24000, 48000) < 0.1 * 0.3 / std::sqrt (2.0));
}

TEST_CASE ("Pitch: +12 semitones doubles the frequency", "[parity][pitch]")
{
    dsp::PitchShifter::Parameters p;
    p.enabled = true;
    p.semitones = 12.0f;
    auto m = makeAt<dsp::PitchShifter> (p, sampleRate);
    StereoBuffer b (96000);
    b.left = b.right = sine (b.size(), 300.0f, 0.3f);
    processInBlocks (m, b);
    // A two-head granular shifter turns a steady tone into grains repeating at the window
    // rate (~22 Hz), so the energy sits on the grain-rate lines nearest 600 Hz rather than
    // exactly on 600 Hz. Check that the strongest component is within 2 % of 600 Hz and
    // that nothing is left at the original pitch.
    double best = 0.0, bestHz = 0.0;
    for (double hz = 400.0; hz <= 800.0; hz += 0.5)
        if (const auto a = toneAmplitude (b.left, hz, 48000, 48000); a > best)
        {
            best = a;
            bestHz = hz;
        }
    CHECK (bestHz == Catch::Approx (600.0).epsilon (0.02));
    CHECK (best > 0.1);
    CHECK (toneAmplitude (b.left, 300.0, 48000, 48000) < 0.05 * best);
    CHECK (allFinite (b.left));
}

//==============================================================================
// Modulation sources.
TEST_CASE ("LFO: identical settings give identical output (deterministic)", "[parity][lfo]")
{
    for (int s = 0; s < dsp::Lfo::numShapes; ++s)
    {
        dsp::Lfo::Parameters p;
        p.shape = static_cast<dsp::Lfo::Shape> (s);
        p.rateHz = 3.3f;
        dsp::Lfo a, b;
        a.setParameters (p);
        b.setParameters (p);
        a.reset();
        b.reset();
        for (int i = 0; i < 5000; ++i)
        {
            const auto va = a.advance (32.0 / sampleRate, 120.0, false, 0.0, false);
            const auto vb = b.advance (32.0 / sampleRate, 120.0, false, 0.0, false);
            REQUIRE (va == vb);
            REQUIRE (std::isfinite (va));
            REQUIRE (va >= -1.0f);
            REQUIRE (va <= 1.0f);
        }
    }
}

TEST_CASE ("LFO: synced to the song position, the phase follows ppq exactly", "[parity][lfo]")
{
    dsp::Lfo::Parameters p;
    p.sync = true;
    p.division = 4; // 1/4 note: one cycle per beat
    dsp::Lfo lfo;
    lfo.setParameters (p);
    lfo.reset();
    for (double ppq : { 0.0, 0.25, 0.5, 3.75, 17.5 })
    {
        lfo.advance (0.0, 120.0, true, ppq, true);
        const auto expected = static_cast<float> (ppq - std::floor (ppq));
        CHECK (lfo.getPhase() == Catch::Approx (expected).margin (1.0e-4));
    }
}

TEST_CASE ("LFO: unipolar output stays in 0..1", "[parity][lfo]")
{
    dsp::Lfo::Parameters p;
    p.unipolar = true;
    p.rateHz = 7.0f;
    p.shape = dsp::Lfo::Shape::square;
    dsp::Lfo lfo;
    lfo.setParameters (p);
    lfo.reset();
    for (int i = 0; i < 4000; ++i)
    {
        const auto v = lfo.advance (32.0 / sampleRate, 120.0, false, 0.0, false);
        REQUIRE (v >= 0.0f);
        REQUIRE (v <= 1.0f);
    }
}

TEST_CASE ("Envelope follower: rises with input and falls back in silence", "[parity][envelope]")
{
    dsp::EnvelopeFollower env;
    env.prepare (sampleRate);
    dsp::EnvelopeFollower::Parameters p;
    p.attackMs = 5.0f;
    p.releaseMs = 100.0f;
    env.setParameters (p);
    StereoBuffer loud (4800);
    loud.left = loud.right = sine (loud.size(), 200.0f, 0.8f);
    std::array<const float*, 2> lp { loud.left.data(), loud.right.data() };
    env.process (lp.data(), 2, static_cast<int> (loud.size()));
    const auto high = env.getValue();
    StereoBuffer quiet (48000);
    std::array<const float*, 2> qp { quiet.left.data(), quiet.right.data() };
    env.process (qp.data(), 2, static_cast<int> (quiet.size()));
    CHECK (high > 0.3f);
    CHECK (env.getValue() < 0.01f);
}

//==============================================================================
// Every new or extended module at the common host sample rates.
TEST_CASE ("0.8 modules run at 44.1, 48, 88.2 and 96 kHz without NaN or runaway", "[parity][samplerate]")
{
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0 })
    {
        INFO ("sample rate " << sr);
        const auto n = static_cast<std::size_t> (2.0 * sr);
        StereoBuffer src (n);
        src.left = noise (n, 0.8f, 71);
        src.right = noise (n, 0.8f, 72);

        auto run = [&] (auto& module) {
            auto b = src;
            processInBlocks (module, b, 333);
            return finiteAndBelow (b, 6.0f);
        };

        dsp::PitchShifter::Parameters pp;
        pp.enabled = true;
        pp.semitones = -7.0f;
        pp.fineCents = 30.0f;
        auto pitch = makeAt<dsp::PitchShifter> (pp, sr);
        CHECK (run (pitch));

        dsp::Equalizer::Parameters ep;
        ep.enabled = true;
        ep.lowGainDb = 15.0f;
        ep.midGainDb = -15.0f;
        ep.midQ = 6.0f;
        ep.highGainDb = 15.0f;
        ep.highHz = 16000.0f;
        auto eq = makeAt<dsp::Equalizer> (ep, sr);
        CHECK (run (eq));

        dsp::StereoWidth::Parameters wp;
        wp.enabled = true;
        wp.width = 2.0f;
        wp.monoBassHz = 500.0f;
        auto width = makeAt<dsp::StereoWidth> (wp, sr);
        CHECK (run (width));

        dsp::Saturation::Parameters sp;
        sp.driveDb = 36.0f;
        sp.focus = 1.0f;
        sp.focusHz = 8000.0f;
        sp.focusBandwidth = 0.3f;
        auto sat = makeAt<dsp::Saturation> (sp, sr);
        CHECK (run (sat));

        dsp::Resampler::Parameters rp;
        rp.driveDb = 24.0f;
        rp.preFilter = true;
        rp.rateHz = 2000.0f;
        auto rs = makeAt<dsp::Resampler> (rp, sr);
        CHECK (run (rs));

        dsp::Delay::Parameters dp;
        dp.feedback = 0.9f;
        dp.drive = 1.0f;
        dp.mode = dsp::Delay::Mode::tape;
        dp.modDepth = 1.0f;
        auto delay = makeAt<dsp::Delay> (dp, sr, 140.0);
        CHECK (run (delay));

        dsp::Reverse::Parameters vp;
        vp.feedback = dsp::Reverse::maxFeedback;
        vp.lowCutHz = 2000.0f;
        vp.highCutHz = 1000.0f;
        auto rev = makeAt<dsp::Reverse> (vp, sr, 140.0);
        CHECK (run (rev));

        dsp::Reverb::Parameters bp;
        bp.mode = dsp::Reverb::Mode::room;
        bp.lowDamping = 1.0f;
        bp.modulation = 1.0f;
        bp.decaySeconds = dsp::Reverb::maxDecaySeconds;
        auto reverb = makeAt<dsp::Reverb> (bp, sr);
        CHECK (run (reverb));
    }
}
