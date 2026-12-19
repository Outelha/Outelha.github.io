// Audio QA renders for listening tests (0.8 release candidate).
//
//   shobeats_audio_qa <output folder>
//
// Generates original test signals (synthesised here: no samples, loops or presets from anyone
// else), renders them through the plugin with 0.7-style settings and with the 0.8 features,
// and writes 24-bit WAV files plus report.md / metrics.csv. Every render is deterministic.
// Output is time-aligned with the dry files: the reported latency is removed, as a DAW's
// delay compensation would.
//
// The numbers in the report are screening aids (level, peaks, steps, mono fold-down, tails,
// CPU). They do not approve the sound: that needs listening.
#include "PluginProcessor.h"
#include "dsp/Utility.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <cstdio>
#include <map>
#include <random>

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 512;
constexpr double signalSeconds = 5.0, tailSeconds = 2.0;
constexpr double bpm = 100.0;
constexpr float twoPi = juce::MathConstants<float>::twoPi;

using Stereo = juce::AudioBuffer<float>;

int samplesFor (double seconds) { return static_cast<int> (seconds * sr); }

float midiHz (float note) { return 440.0f * std::pow (2.0f, (note - 69.0f) / 12.0f); }

void normalise (Stereo& b, float peakDb = -6.0f)
{
    const auto peak = std::max (b.getMagnitude (0, 0, b.getNumSamples()), b.getMagnitude (1, 0, b.getNumSamples()));
    if (peak > 0.0f)
        b.applyGain (juce::Decibels::decibelsToGain (peakDb) / peak);
}

// --- Test signals --------------------------------------------------------------------------
Stereo piano()
{
    Stereo b (2, samplesFor (signalSeconds));
    b.clear();
    // Broken chords C - Am - F - G, slightly inharmonic partials, hammer noise.
    const float chords[4][3] = { { 60, 64, 67 }, { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 } };
    std::mt19937 rng (1);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    const auto beat = 60.0 / bpm;
    int k = 0;
    for (double t0 = 0.0; t0 < signalSeconds - 0.5; t0 += beat * 0.5, ++k)
    {
        const auto& c = chords[(k / 6) % 4];
        const auto note = c[k % 3] + ((k % 6) >= 3 ? 12.0f : 0.0f);
        const auto f = midiHz (note);
        const auto pan = 0.5f + 0.3f * std::sin (static_cast<float> (k));
        const auto start = samplesFor (t0);
        for (int i = 0; start + i < b.getNumSamples(); ++i)
        {
            const auto t = static_cast<float> (i) / static_cast<float> (sr);
            if (t > 3.0f)
                break;
            float s = 0.0f;
            for (int h = 1; h <= 12; ++h)
            {
                const auto fh = f * static_cast<float> (h) * std::sqrt (1.0f + 0.0004f * static_cast<float> (h * h));
                if (fh > 18000.0f)
                    break;
                s += std::sin (twoPi * fh * t) * std::pow (static_cast<float> (h), -1.2f) * std::exp (-t * (0.9f + 0.45f * static_cast<float> (h)));
            }
            if (i < 200)
                s += 0.15f * u (rng) * (1.0f - static_cast<float> (i) / 200.0f);
            b.addSample (0, start + i, s * (1.0f - pan));
            b.addSample (1, start + i, s * pan);
        }
    }
    normalise (b);
    return b;
}

Stereo guitar()
{
    // Karplus-Strong plucks: a riff on the low strings plus a few higher notes.
    Stereo b (2, samplesFor (signalSeconds));
    b.clear();
    const float riff[] = { 40, 43, 45, 40, 47, 45, 43, 52, 40, 43, 45, 50, 47, 45, 43, 40 };
    std::mt19937 rng (2);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    const auto step = 60.0 / bpm * 0.5;
    for (int n = 0; n < 16 && n * step < signalSeconds - 0.4; ++n)
    {
        const auto period = static_cast<int> (sr / midiHz (riff[n]));
        std::vector<float> line (static_cast<size_t> (period));
        for (auto& x : line)
            x = u (rng);
        const auto start = samplesFor (n * step);
        float prev = 0.0f;
        const auto pan = n % 2 == 0 ? 0.4f : 0.6f;
        for (int i = 0; start + i < b.getNumSamples() && i < samplesFor (2.0); ++i)
        {
            auto& x = line[static_cast<size_t> (i % period)];
            const auto y = 0.996f * 0.5f * (x + prev);
            prev = x;
            x = y;
            b.addSample (0, start + i, y * (1.0f - pan));
            b.addSample (1, start + i, y * pan);
        }
    }
    normalise (b);
    return b;
}

Stereo synth()
{
    // Two detuned saws through an enveloped low-pass: a mono lead, centred.
    Stereo b (2, samplesFor (signalSeconds));
    b.clear();
    const float melody[] = { 57, 60, 64, 62, 60, 67, 65, 64, 62, 60, 57, 55, 57, 60, 62, 64 };
    const auto step = 60.0 / bpm * 0.5;
    float ph1 = 0.0f, ph2 = 0.0f, lp = 0.0f, lp2 = 0.0f;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const auto t = static_cast<double> (i) / sr;
        const auto n = static_cast<int> (t / step);
        if (n >= 16)
            break;
        const auto tn = static_cast<float> (t - n * step);
        const auto f = midiHz (melody[n]);
        ph1 += f / static_cast<float> (sr);
        ph2 += f * 1.006f / static_cast<float> (sr);
        ph1 -= std::floor (ph1);
        ph2 -= std::floor (ph2);
        const auto saw = (2.0f * ph1 - 1.0f) + (2.0f * ph2 - 1.0f);
        const auto cutoff = 300.0f + 4000.0f * std::exp (-tn * 8.0f);
        const auto a = 1.0f - std::exp (-twoPi * cutoff / static_cast<float> (sr));
        lp += a * (saw - lp);
        lp2 += a * (lp - lp2);
        const auto env = std::min (1.0f, tn * 200.0f) * std::exp (-tn * 1.5f);
        b.setSample (0, i, lp2 * env);
        b.setSample (1, i, lp2 * env);
    }
    normalise (b);
    return b;
}

Stereo melodyLoop()
{
    // A two-bar bell-like melody (sine + octave partial), looped.
    Stereo b (2, samplesFor (signalSeconds));
    b.clear();
    const float notes[] = { 72, 76, 79, 76, 74, 77, 81, 77, 72, 79, 76, 84, 83, 79, 74, 71 };
    const auto step = 60.0 / bpm * 0.25 * 2.0;
    for (int n = 0; n * step < signalSeconds - 0.3; ++n)
    {
        const auto f = midiHz (notes[n % 16]);
        const auto start = samplesFor (n * step);
        const auto pan = 0.5f + 0.35f * std::sin (0.9f * static_cast<float> (n));
        for (int i = 0; start + i < b.getNumSamples() && i < samplesFor (1.2); ++i)
        {
            const auto t = static_cast<float> (i) / static_cast<float> (sr);
            const auto s = (std::sin (twoPi * f * t) + 0.3f * std::sin (twoPi * 2.0f * f * t) * std::exp (-t * 6.0f))
                           * std::min (1.0f, t * 400.0f) * std::exp (-t * 3.0f);
            b.addSample (0, start + i, s * (1.0f - pan));
            b.addSample (1, start + i, s * pan);
        }
    }
    normalise (b);
    return b;
}

Stereo drums()
{
    // Kick (pitch-swept sine), snare (tone + band noise), hats (high-passed noise).
    Stereo b (2, samplesFor (signalSeconds));
    b.clear();
    std::mt19937 rng (3);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    const auto sixteenth = 60.0 / bpm / 4.0;
    for (int s = 0; s * sixteenth < signalSeconds - 0.3; ++s)
    {
        const auto start = samplesFor (s * sixteenth);
        const auto pos = s % 16;
        const bool kick = pos == 0 || pos == 7 || pos == 10;
        const bool snare = pos == 4 || pos == 12;
        const bool hat = pos % 2 == 0;
        float hp = 0.0f, prevNoise = 0.0f, bp1 = 0.0f, bp2 = 0.0f;
        for (int i = 0; start + i < b.getNumSamples() && i < samplesFor (0.6); ++i)
        {
            const auto t = static_cast<float> (i) / static_cast<float> (sr);
            float l = 0.0f, r = 0.0f;
            if (kick)
            {
                const auto f = 45.0f + 90.0f * std::exp (-t * 30.0f);
                const auto k = std::sin (twoPi * (45.0f * t + 90.0f / 30.0f * (1.0f - std::exp (-t * 30.0f)))) * std::exp (-t * 7.0f);
                juce::ignoreUnused (f);
                l += k;
                r += k;
            }
            const auto noise = u (rng);
            if (snare)
            {
                bp1 += 0.35f * (noise - bp1);
                bp2 += 0.35f * (bp1 - bp2);
                const auto sn = 0.5f * std::sin (twoPi * 185.0f * t) * std::exp (-t * 20.0f) + 0.7f * (bp1 - bp2) * std::exp (-t * 14.0f);
                l += sn * 0.9f;
                r += sn;
            }
            if (hat && i < samplesFor (0.08))
            {
                hp = 0.6f * (hp + noise - prevNoise);
                const auto h = 0.25f * hp * std::exp (-t * 60.0f);
                l += h * 1.2f;
                r += h * 0.6f;
            }
            prevNoise = noise;
            b.addSample (0, start + i, l);
            b.addSample (1, start + i, r);
        }
    }
    normalise (b);
    return b;
}

Stereo pad()
{
    // Four-voice detuned-saw chords, slow attack, gentle low-pass, wide stereo.
    Stereo b (2, samplesFor (signalSeconds));
    b.clear();
    const float chords[3][4] = { { 48, 55, 60, 64 }, { 45, 52, 57, 60 }, { 50, 57, 62, 65 } };
    const auto chordLen = signalSeconds / 3.0;
    std::array<float, 16> phase {};
    float lpL = 0.0f, lpR = 0.0f;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const auto t = static_cast<double> (i) / sr;
        const auto c = std::min (2, static_cast<int> (t / chordLen));
        const auto tc = static_cast<float> (t - c * chordLen);
        float l = 0.0f, r = 0.0f;
        for (int v = 0; v < 4; ++v)
            for (int d = 0; d < 2; ++d)
            {
                auto& ph = phase[static_cast<size_t> (v * 2 + d)];
                ph += midiHz (chords[c][v]) * (d == 0 ? 0.997f : 1.003f) / static_cast<float> (sr);
                ph -= std::floor (ph);
                const auto saw = 2.0f * ph - 1.0f;
                (d == 0 ? l : r) += saw;
            }
        const auto env = std::min (1.0f, tc / 0.8f) * std::min (1.0f, (static_cast<float> (chordLen) - tc) / 0.3f);
        lpL += 0.05f * (l - lpL);
        lpR += 0.05f * (r - lpR);
        b.setSample (0, i, lpL * env);
        b.setSample (1, i, lpR * env);
    }
    normalise (b);
    return b;
}

// --- Rendering -----------------------------------------------------------------------------
struct Event
{
    double time;
    std::string id;
    float value;
};

struct Render
{
    std::string folder, file, signal, description;
    std::vector<std::pair<std::string, float>> params;
    std::vector<Event> events;
};

void setParam (sfx::ShobeatsAudioProcessor& p, const std::string& id, float value)
{
    auto* param = p.getState().getParameter (id);
    if (param == nullptr)
    {
        std::fprintf (stderr, "unknown parameter %s\n", id.c_str());
        std::exit (2);
    }
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

struct Result
{
    Stereo audio;
    double cpuPercent = 0.0;
    int latency = 0;
};

Result renderThrough (const Stereo& dry, const Render& r)
{
    sfx::ShobeatsAudioProcessor p;
    p.setFallbackBpm (bpm);
    for (const auto& [id, v] : r.params)
        setParam (p, id, v);
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::stereo());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    p.setBusesLayout (layout);
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
    p.updateReportedLatency();
    const auto latency = p.getLatencySamples();

    const auto total = dry.getNumSamples() + samplesFor (tailSeconds) + latency;
    Stereo out (2, total);
    out.clear();
    for (int ch = 0; ch < 2; ++ch)
        out.copyFrom (ch, 0, dry, ch, 0, dry.getNumSamples());

    juce::MidiBuffer midi;
    size_t nextEvent = 0;
    double seconds = 0.0;
    for (int start = 0; start < total; start += block)
    {
        const auto t = start / sr;
        while (nextEvent < r.events.size() && r.events[nextEvent].time <= t)
        {
            setParam (p, r.events[nextEvent].id, r.events[nextEvent].value);
            p.updateReportedLatency();
            ++nextEvent;
        }
        const auto len = std::min (block, total - start);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, start, len);
        const auto t0 = std::chrono::steady_clock::now();
        p.processBlock (view, midi);
        seconds += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    }

    // Remove the latency the host would compensate (the latency at the start of the render).
    Result res;
    res.latency = latency;
    res.audio.setSize (2, total - latency);
    for (int ch = 0; ch < 2; ++ch)
        res.audio.copyFrom (ch, 0, out, ch, latency, total - latency);
    res.cpuPercent = 100.0 * seconds / (total / sr);
    return res;
}

// Pitch shifter alone, for the window-length (latency) comparison.
Stereo renderPitchWindow (const Stereo& dry, float semitones, float windowMs)
{
    sfx::dsp::PitchShifter ps;
    ps.prepare (sr, 2, windowMs);
    sfx::dsp::PitchShifter::Parameters pp;
    pp.enabled = true;
    pp.semitones = semitones;
    ps.setParameters (pp);
    const auto lat = ps.getLatencySamples();
    const auto total = dry.getNumSamples() + lat;
    Stereo b (2, total);
    b.clear();
    for (int ch = 0; ch < 2; ++ch)
        b.copyFrom (ch, 0, dry, ch, 0, dry.getNumSamples());
    for (int start = 0; start < total; start += block)
    {
        const auto len = std::min (block, total - start);
        float* ptrs[2] = { b.getWritePointer (0, start), b.getWritePointer (1, start) };
        ps.process (ptrs, 2, len);
    }
    Stereo out (2, dry.getNumSamples());
    for (int ch = 0; ch < 2; ++ch)
        out.copyFrom (ch, 0, b, ch, lat, dry.getNumSamples());
    return out;
}

// --- Metrics -------------------------------------------------------------------------------
struct Metrics
{
    float peakDb = -200.0f, rmsDb = -200.0f, shortTermMaxDb = -200.0f, maxStep = 0.0f;
    float correlation = 1.0f, monoLossDb = 0.0f, monoRmsDb = -200.0f, tailDb = -200.0f;
    int nonFinite = 0;
};

float toDb (double x) { return x > 1.0e-10 ? static_cast<float> (20.0 * std::log10 (x)) : -200.0f; }

Metrics measure (const Stereo& b, int signalLength)
{
    Metrics m;
    const auto n = b.getNumSamples();
    double sum = 0.0, sumMono = 0.0, lr = 0.0, ll = 0.0, rr = 0.0;
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const auto l = b.getSample (0, i), r = b.getSample (1, i);
        if (! std::isfinite (l) || ! std::isfinite (r))
        {
            ++m.nonFinite;
            continue;
        }
        peak = std::max ({ peak, std::abs (l), std::abs (r) });
        if (i < signalLength)
        {
            sum += 0.5 * (static_cast<double> (l) * l + static_cast<double> (r) * r);
            const auto mono = 0.5 * (static_cast<double> (l) + r);
            sumMono += mono * mono;
            lr += static_cast<double> (l) * r;
            ll += static_cast<double> (l) * l;
            rr += static_cast<double> (r) * r;
        }
        if (i > 0)
            m.maxStep = std::max ({ m.maxStep, std::abs (l - b.getSample (0, i - 1)), std::abs (r - b.getSample (1, i - 1)) });
    }
    m.peakDb = toDb (peak);
    m.rmsDb = toDb (std::sqrt (sum / std::max (1, signalLength)));
    m.correlation = (ll > 0.0 && rr > 0.0) ? static_cast<float> (lr / std::sqrt (ll * rr)) : 1.0f;
    m.monoLossDb = toDb (std::sqrt (sumMono / std::max (1.0e-20, sum)));
    m.monoRmsDb = toDb (std::sqrt (sumMono / std::max (1, signalLength)));

    // Loudest 400 ms window (catches sudden loudness jumps that the average hides).
    const auto win = samplesFor (0.4), hop = samplesFor (0.1);
    for (int s = 0; s + win <= n; s += hop)
    {
        double acc = 0.0;
        for (int i = s; i < s + win; ++i)
            acc += 0.5 * (static_cast<double> (b.getSample (0, i)) * b.getSample (0, i) + static_cast<double> (b.getSample (1, i)) * b.getSample (1, i));
        m.shortTermMaxDb = std::max (m.shortTermMaxDb, toDb (std::sqrt (acc / win)));
    }
    // Level of the last 0.5 s of the tail (feedback paths must die away, or hold when frozen).
    double tail = 0.0;
    const auto tailStart = std::max (0, n - samplesFor (0.5));
    for (int i = tailStart; i < n; ++i)
        tail += 0.5 * (static_cast<double> (b.getSample (0, i)) * b.getSample (0, i) + static_cast<double> (b.getSample (1, i)) * b.getSample (1, i));
    m.tailDb = toDb (std::sqrt (tail / std::max (1, n - tailStart)));
    return m;
}

// Spectral purity of a pitch-shifted sine: energy more than a semitone away from the target, in dB.
float spuriousDb (float inHz, float semitones, float windowMs)
{
    Stereo s (2, samplesFor (2.0));
    for (int i = 0; i < s.getNumSamples(); ++i)
    {
        const auto v = 0.5f * std::sin (twoPi * inHz * static_cast<float> (i) / static_cast<float> (sr));
        s.setSample (0, i, v);
        s.setSample (1, i, v);
    }
    const auto out = renderPitchWindow (s, semitones, windowMs);
    constexpr int order = 15, size = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> data (2 * size, 0.0f);
    const auto offset = samplesFor (0.5);
    for (int i = 0; i < size; ++i)
    {
        const auto w = 0.5f - 0.5f * std::cos (twoPi * static_cast<float> (i) / static_cast<float> (size - 1));
        data[static_cast<size_t> (i)] = out.getSample (0, offset + i) * w;
    }
    fft.performFrequencyOnlyForwardTransform (data.data());
    const auto target = inHz * std::pow (2.0f, semitones / 12.0f);
    double inBand = 0.0, total = 0.0;
    for (int k = 1; k < size / 2; ++k)
    {
        const auto f = static_cast<float> (k) * static_cast<float> (sr) / static_cast<float> (size);
        const auto e = static_cast<double> (data[static_cast<size_t> (k)]) * data[static_cast<size_t> (k)];
        total += e;
        // Within one semitone of the target counts as "the note": a granular shifter spreads
        // its output over lines spaced by the grain rate around it (heard as roughness).
        if (std::abs (12.0f * std::log2 (f / target)) < 1.0f)
            inBand += e;
    }
    return toDb (std::sqrt ((total - inBand) / std::max (1.0e-20, total)));
}

void writeWav (const juce::File& file, const Stereo& b)
{
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    juce::WavAudioFormat wav;
    auto stream = file.createOutputStream();
    if (stream == nullptr)
    {
        std::fprintf (stderr, "cannot write %s\n", file.getFullPathName().toRawUTF8());
        std::exit (3);
    }
    std::unique_ptr<juce::OutputStream> os (stream.release());
    auto writer = wav.createWriterFor (os, juce::AudioFormatWriterOptions {}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    if (writer == nullptr)
        std::exit (3);
    writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

Stereo withTail (const Stereo& dry)
{
    Stereo b (2, dry.getNumSamples() + samplesFor (tailSeconds));
    b.clear();
    for (int ch = 0; ch < 2; ++ch)
        b.copyFrom (ch, 0, dry, ch, 0, dry.getNumSamples());
    return b;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf (stderr, "usage: shobeats_audio_qa <output folder>\n");
        return 1;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::File outDir (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    outDir.createDirectory();

    std::map<std::string, Stereo> signals {
        { "piano", piano() }, { "guitar", guitar() }, { "synth", synth() },
        { "melody", melodyLoop() }, { "drums", drums() }, { "pad", pad() },
    };

    std::vector<Render> renders;
    auto add = [&] (std::string folder, std::string file, std::string signal, std::string description,
                    std::vector<std::pair<std::string, float>> params, std::vector<Event> events = {})
    { renders.push_back ({ std::move (folder), std::move (file), std::move (signal), std::move (description), std::move (params), std::move (events) }); };

    // 1 Saturation (choice values are indices: Soft 0, Warm 1, Hard 2, Fuzz 3, Fold 4)
    for (auto* s : { "guitar", "drums" })
    {
        add ("01_saturation", "v07_warm_18dB", s, "0.7 controls: Warm, 18 dB drive", { { "satEnabled", 1 }, { "satMode", 1 }, { "satDrive", 18 }, { "satOutput", -6 } });
        add ("01_saturation", "v08_focus_2k5", s, "0.8 Focus: saturation focused around 2.5 kHz (Focus 80 %, 1.5 oct)", { { "satEnabled", 1 }, { "satMode", 1 }, { "satDrive", 18 }, { "satOutput", -6 }, { "satFreq", 2500 }, { "satFocus", 0.8f } });
    }
    // 2 Resampler
    for (auto* s : { "synth", "drums" })
    {
        add ("02_resampler", "v07_8k_10bit", s, "0.7 controls: 8 kHz, 10 bit", { { "rsEnabled", 1 }, { "rsRate", 8000 }, { "rsBits", 10 } });
        add ("02_resampler", "v08_drive_prefilter", s, "0.8: + 12 dB drive and anti-alias pre-filter", { { "rsEnabled", 1 }, { "rsRate", 8000 }, { "rsBits", 10 }, { "rsDrive", 12 }, { "rsPreFilter", 1 } });
    }
    // 3 Tape
    for (auto* s : { "piano", "pad" })
    {
        add ("03_tape", "v07_wow_flutter", s, "0.7 controls: wow 40 %, flutter 30 %, age 30 %", { { "tapeEnabled", 1 }, { "tapeWow", 0.4f }, { "tapeFlutter", 0.3f }, { "tapeAge", 0.3f } });
        add ("03_tape", "v08_scrape_flux", s, "0.8: slow wow 0.3 Hz, scrape 50 %, flux 50 %, low cut 60 Hz", { { "tapeEnabled", 1 }, { "tapeWow", 0.4f }, { "tapeFlutter", 0.3f }, { "tapeAge", 0.3f }, { "tapeWowRate", 0.3f }, { "tapeScrape", 0.5f }, { "tapeFlux", 0.5f }, { "tapeLowCut", 60 } });
    }
    // 4 Chorus
    for (auto* s : { "guitar", "pad" })
    {
        add ("04_chorus", "v07_default", s, "0.7 controls: rate 0.8 Hz, depth 50 %, mix 50 %", { { "chorusEnabled", 1 } });
        add ("04_chorus", "v08_triangle_analog", s, "0.8: triangle waveform, analog drive 60 %", { { "chorusEnabled", 1 }, { "chorusWave", 1 }, { "chorusDrive", 0.6f } });
    }
    // 5 Tremolo (no new tremolo controls in 0.8; the matrix can move its rate and depth)
    for (auto* s : { "pad", "synth" })
    {
        add ("05_tremolo", "v07_default", s, "0.7 controls: 4 Hz, depth 60 %", { { "tremEnabled", 1 } });
        add ("05_tremolo", "v08_lfo_on_rate", s, "0.8 matrix: LFO 1 (sine 0.2 Hz) on tremolo rate, 60 %", { { "tremEnabled", 1 }, { "lfo1Rate", 0.2f }, { sfx::modSourceId (0), 1 }, { sfx::modTargetId (0), 16 }, { sfx::modAmountId (0), 0.6f } });
    }
    // 6 Reverse
    for (auto* s : { "melody", "piano" })
    {
        add ("06_reverse", "v07_default", s, "0.7 controls: 500 ms, mix 50 %", { { "revEnabled", 1 } });
        add ("06_reverse", "v08_feedback_filters", s, "0.8: feedback 60 %, low cut 300 Hz, high cut 5 kHz", { { "revEnabled", 1 }, { "revFeedback", 0.6f }, { "revLowCut", 300 }, { "revHighCut", 5000 } });
    }
    // 7 Delay (Digital 0, Tape 1, Analog 2)
    for (auto* s : { "melody", "drums" })
    {
        add ("07_delay", "v07_fb55", s, "0.7 controls: synced 1/8 dotted default, feedback 55 %, mix 35 %", { { "delayEnabled", 1 }, { "delayFeedback", 0.55f }, { "delayMix", 0.35f } });
        add ("07_delay", "v08_tape_drive_mod", s, "0.8: Tape character, drive 60 %, mod 40 %", { { "delayEnabled", 1 }, { "delayFeedback", 0.55f }, { "delayMix", 0.35f }, { "delayMode", 1 }, { "delayDrive", 0.6f }, { "delayMod", 0.4f } });
        add ("07_delay", "v08_analog_maxfb", s, "0.8: Analog character, 90 % feedback, full drive (stability check)", { { "delayEnabled", 1 }, { "delayFeedback", 0.9f }, { "delayMix", 0.35f }, { "delayMode", 2 }, { "delayDrive", 1.0f } });
    }
    add ("07_delay", "v08_freeze_at_2s", "melody", "0.8: Freeze switched on at 2.0 s and off at 5.5 s", { { "delayEnabled", 1 }, { "delayFeedback", 0.5f }, { "delayMix", 0.5f } },
         { { 2.0, "delayFreeze", 1 }, { 5.5, "delayFreeze", 0 } });
    // 8 Reverb (Classic 0, Room 1, Plate 2)
    for (auto* s : { "drums", "piano" })
    {
        add ("08_reverb", "v07_classic", s, "0.7 controls: decay 2.5 s, mix 30 %", { { "reverbEnabled", 1 } });
        add ("08_reverb", "v08_room", s, "0.8: Room character", { { "reverbEnabled", 1 }, { "reverbMode", 1 } });
        add ("08_reverb", "v08_plate_lowdamp_mod", s, "0.8: Plate, low damping 40 %, modulation 60 %", { { "reverbEnabled", 1 }, { "reverbMode", 2 }, { "reverbLowDamp", 0.4f }, { "reverbMod", 0.6f } });
    }
    // 9 Pitch (plugin, 46 ms window)
    for (auto* s : { "piano", "guitar", "drums" })
        for (const float st : { -12.0f, 7.0f, 12.0f })
            add ("09_pitch", (st > 0 ? "p" : "m") + std::to_string (static_cast<int> (std::abs (st))) + "st", s,
                 "0.8 Pitch " + std::to_string (static_cast<int> (st)) + " st, mix 100 %", { { "pitchEnabled", 1 }, { "pitchSemitones", st } });
    add ("09_pitch", "m12st", "pad", "0.8 Pitch -12 st, mix 100 %", { { "pitchEnabled", 1 }, { "pitchSemitones", -12 } });
    add ("09_pitch", "toggle_every_second", "piano", "0.8 Pitch +7 st switched on and off every second (transition check; the 23 ms delay step is expected)",
         { { "pitchSemitones", 7 } }, { { 1.0, "pitchEnabled", 1 }, { 2.0, "pitchEnabled", 0 }, { 3.0, "pitchEnabled", 1 }, { 4.0, "pitchEnabled", 0 } });
    // 10 EQ and width
    add ("10_eq_width", "eq_smile", "synth", "0.8 EQ: low +6 dB, mid -4 dB, high +6 dB", { { "eqEnabled", 1 }, { "eqLowGain", 6 }, { "eqMidGain", -4 }, { "eqHighGain", 6 } });
    add ("10_eq_width", "eq_smile", "drums", "0.8 EQ: low +6 dB, mid -4 dB, high +6 dB", { { "eqEnabled", 1 }, { "eqLowGain", 6 }, { "eqMidGain", -4 }, { "eqHighGain", 6 } });
    add ("10_eq_width", "width_180_monobass150", "pad", "0.8 Width 180 %, mono bass below 150 Hz", { { "widthEnabled", 1 }, { "widthAmount", 1.8f }, { "widthMonoBass", 150 } });
    add ("10_eq_width", "width_0_mono", "pad", "0.8 Width 0 % (mono)", { { "widthEnabled", 1 }, { "widthAmount", 0.0f } });
    // 11 Modulation matrix
    add ("11_modulation", "lfo_smoothrandom_rsrate", "synth", "LFO 1 smooth random 2 Hz on resampler rate, 70 %",
         { { "rsEnabled", 1 }, { "rsRate", 9000 }, { "rsBits", 12 }, { "lfo1Shape", 6 }, { "lfo1Rate", 2 }, { sfx::modSourceId (0), 1 }, { sfx::modTargetId (0), 5 }, { sfx::modAmountId (0), 0.7f } });
    add ("11_modulation", "lfo_sync_chorus_depth", "pad", "LFO 2 triangle synced 1/2 on chorus depth, 80 %",
         { { "chorusEnabled", 1 }, { "lfo2Shape", 1 }, { "lfo2Sync", 1 }, { sfx::modSourceId (0), 2 }, { sfx::modTargetId (0), 14 }, { sfx::modAmountId (0), 0.8f } });
    add ("11_modulation", "envelope_reverb_mix", "drums", "Envelope on reverb mix, -80 % (ducked reverb), sensitivity 12 dB",
         { { "reverbEnabled", 1 }, { "reverbMix", 0.5f }, { "envGain", 12 }, { sfx::modSourceId (0), 3 }, { sfx::modTargetId (0), 29 }, { sfx::modAmountId (0), -0.8f } });
    add ("11_modulation", "lfo_on_delay_time", "melody", "LFO 1 sine 0.5 Hz on delay time, 20 % (pitch wobble is expected)",
         { { "delayEnabled", 1 }, { "delaySync", 0 }, { "delayTime", 300 }, { "delayMix", 0.4f }, { "lfo1Rate", 0.5f }, { sfx::modSourceId (0), 1 }, { sfx::modTargetId (0), 21 }, { sfx::modAmountId (0), 0.2f } });

    // Check the matrix target indices used above.
    for (const auto& [index, id] : { std::pair { 16, "tremRate" }, std::pair { 5, "rsRate" }, std::pair { 14, "chorusDepth" }, std::pair { 29, "reverbMix" }, std::pair { 21, "delayTime" } })
        if (std::string (sfx::modTargets[static_cast<size_t> (index)].paramId) != id)
        {
            std::fprintf (stderr, "mod target %d is not %s\n", index, id);
            return 4;
        }

    juce::String csv ("folder,file,signal,description,peak_dBFS,rms_dB,rms_change_dB,short_term_max_dB,max_step,correlation,mono_loss_dB,mono_change_dB,tail_last_0.5s_dB,non_finite,cpu_percent,latency_samples\n");
    juce::String md;
    md << "# SHOBEATS FX 0.8 - audio QA renders\n\n"
       << "Generated by `tools/audio_qa` (48 kHz, 24-bit WAV, " << signalSeconds << " s of signal + " << tailSeconds << " s of silence for tails, " << bpm << " BPM).\n"
       << "Every test signal is synthesised by the tool itself: no third-party samples, loops or presets.\n"
       << "Renders are aligned with the dry files (the reported latency is removed, as a DAW does).\n\n"
       << "**These numbers only screen for problems. They do not approve the sound: listen to the files.**\n\n"
       << "Columns: peak; RMS over the signal part; RMS change against the dry signal; loudest 400 ms window;\n"
       << "largest sample-to-sample step (a click candidate when much larger than the dry file's);\n"
       << "L/R correlation; mono change = level of the (L+R)/2 fold-down against the dry fold-down (compare with the RMS change:\n"
       << "much lower means the effect loses level in mono); level of the last 0.5 s of the tail (tape hiss keeps it near -59 dB);\n"
       << "non-finite samples; CPU of the render on the build machine (one instance, % of real time).\n\n";

    std::map<std::string, Metrics> dryMetrics;
    md << "## 00_dry\n\n| File | Peak | RMS | Max step | Corr. | Mono loss |\n| --- | --- | --- | --- | --- | --- |\n";
    for (const auto& [name, s] : signals)
    {
        const auto dry = withTail (s);
        writeWav (outDir.getChildFile ("00_dry").getChildFile (name + "__dry.wav"), dry);
        const auto m = measure (dry, s.getNumSamples());
        dryMetrics[name] = m;
        md << "| " << name << "__dry.wav | " << juce::String (m.peakDb, 1) << " | " << juce::String (m.rmsDb, 1) << " | "
           << juce::String (m.maxStep, 3) << " | " << juce::String (m.correlation, 2) << " | " << juce::String (m.monoLossDb, 1) << " |\n";
        csv << "00_dry," << name << "__dry.wav," << name << ",dry," << m.peakDb << "," << m.rmsDb << ",0," << m.shortTermMaxDb << "," << m.maxStep << ","
            << m.correlation << "," << m.monoLossDb << ",0," << m.tailDb << "," << m.nonFinite << ",0,0\n";
    }

    std::string currentFolder;
    int warnings = 0;
    for (const auto& r : renders)
    {
        const auto& dry = signals.at (r.signal);
        const auto res = renderThrough (dry, r);
        const auto fileName = r.signal + "__" + r.file + ".wav";
        writeWav (outDir.getChildFile (r.folder).getChildFile (fileName), res.audio);
        const auto m = measure (res.audio, dry.getNumSamples());
        const auto& d = dryMetrics.at (r.signal);
        const auto change = m.rmsDb - d.rmsDb;

        juce::StringArray flags;
        if (m.nonFinite > 0)
            flags.add ("NON-FINITE");
        if (m.peakDb > -0.1f)
            flags.add ("peak near/over 0 dBFS");
        if (std::abs (change) > 6.0f)
            flags.add ("level change > 6 dB");
        if (m.maxStep > 4.0f * d.maxStep + 0.05f)
            flags.add ("large step: listen for clicks");
        const auto monoChange = m.monoRmsDb - d.monoRmsDb;
        if (monoChange < change - 3.0f)
            flags.add ("mono fold-down loses > 3 dB more than stereo");
        // Echo/reverb tails and tape hiss are expected after the signal stops.
        const bool tailExpected = r.folder == "07_delay" || r.folder == "08_reverb" || r.folder == "03_tape"
                                  || (r.folder == "06_reverse" && r.file.find ("feedback") != std::string::npos);
        if (m.tailDb > -60.0f && ! tailExpected)
            flags.add ("tail still sounding");
        warnings += flags.size();

        if (r.folder != currentFolder)
        {
            currentFolder = r.folder;
            md << "\n## " << r.folder << "\n\n| File | Settings | Peak | RMS change | Loudest 400 ms | Max step | Corr. | Mono change | Tail end | CPU | Flags |\n"
               << "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |\n";
        }
        md << "| " << fileName << " | " << r.description << " | " << juce::String (m.peakDb, 1) << " | " << juce::String (change, 1) << " dB | "
           << juce::String (m.shortTermMaxDb, 1) << " | " << juce::String (m.maxStep, 3) << " | " << juce::String (m.correlation, 2) << " | "
           << juce::String (monoChange, 1) << " dB | " << juce::String (m.tailDb, 0) << " | " << juce::String (res.cpuPercent, 2) << " % | "
           << (flags.isEmpty() ? juce::String ("-") : flags.joinIntoString ("; ")) << " |\n";
        csv << r.folder << "," << fileName << "," << r.signal << ",\"" << r.description << "\"," << m.peakDb << "," << m.rmsDb << "," << change << ","
            << m.shortTermMaxDb << "," << m.maxStep << "," << m.correlation << "," << m.monoLossDb << "," << monoChange << "," << m.tailDb << "," << m.nonFinite << ","
            << res.cpuPercent << "," << res.latency << "\n";
        std::printf ("%-16s %-36s %s\n", r.folder.c_str(), fileName.c_str(), flags.joinIntoString ("; ").toRawUTF8());
    }

    // Pitch window length = latency trade-off.
    md << "\n## 12_pitch_window (latency trade-off)\n\n"
       << "The pitch shifter's latency is half its grain window. Shorter windows mean less delay but\n"
       << "a faster grain rate (heard as roughness or buzz) and broken low notes once the window is shorter\n"
       << "than about two periods (82 Hz = 12 ms period). Columns after the grain rate: energy more than one\n"
       << "semitone away from the target when shifting a pure tone (lower is cleaner). The shipped window is 46 ms.\n\n"
       << "| Window | Latency | Grain rate at +7 st | 82 Hz +7 st | 220 Hz +7 st | 220 Hz -12 st | 880 Hz +12 st |\n| --- | --- | --- | --- | --- | --- | --- |\n";
    for (const float w : { 46.0f, 30.0f, 20.0f, 12.0f })
    {
        const auto lat = sfx::dsp::PitchShifter::latencyFor (sr, w);
        md << "| " << juce::String (w, 0) << " ms | " << lat << " samples (" << juce::String (1000.0 * lat / sr, 1) << " ms) | "
           << juce::String ((1.0 - std::pow (2.0, 7.0 / 12.0)) * -sr / (2.0 * (lat - 2)), 1) << " Hz | "
           << juce::String (spuriousDb (82.4f, 7, w), 1) << " dB | " << juce::String (spuriousDb (220, 7, w), 1) << " dB | "
           << juce::String (spuriousDb (220, -12, w), 1) << " dB | " << juce::String (spuriousDb (880, 12, w), 1) << " dB |\n";
        for (auto* s : { "piano", "guitar", "drums" })
        {
            const auto out = renderPitchWindow (signals.at (s), 7.0f, w);
            writeWav (outDir.getChildFile ("12_pitch_window").getChildFile (std::string (s) + "__p7st_window" + std::to_string (static_cast<int> (w)) + "ms.wav"), withTail (out));
        }
    }
    md << "\nFiles: `12_pitch_window/<signal>__p7st_window<N>ms.wav` (DSP module alone, +7 st).\n";
    md << "\nScreening flags raised: " << warnings << " (see the Flags column; a flag means *listen closely*, not *broken*).\n";

    outDir.getChildFile ("report.md").replaceWithText (md);
    outDir.getChildFile ("metrics.csv").replaceWithText (csv);
    std::printf ("%d renders, %d flags\n", static_cast<int> (renders.size()), warnings);
    return 0;
}
