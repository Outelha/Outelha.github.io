// Measures processing cost of the real processor: for each sample rate and configuration,
// renders N seconds of noise in 512-sample blocks and reports the wall-clock time as a
// percentage of real time (100 % = one full CPU core for one plugin instance), plus the
// latency reported to the host. Single-threaded; the median of 3 runs is printed.
#include "PluginProcessor.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <string>

namespace
{
void set (sfx::ShobeatsAudioProcessor& p, const char* id, float value)
{
    auto* param = p.getState().getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

enum class Config
{
    allOff,
    allPedals,
    everything,
    everythingModulated
};

const char* name (Config c)
{
    switch (c)
    {
        case Config::allOff: return "all modules off";
        case Config::allPedals: return "8 pedals on";
        case Config::everything: return "8 pedals + pitch/EQ/width";
        case Config::everythingModulated: return "all on + 8 mod slots";
    }
    return "";
}

void configure (sfx::ShobeatsAudioProcessor& p, Config c)
{
    namespace ID = sfx::ParamID;
    for (auto* id : { ID::satEnabled, ID::rsEnabled, ID::tapeEnabled, ID::chorusEnabled, ID::tremEnabled, ID::revEnabled, ID::delayEnabled, ID::reverbEnabled })
        set (p, id, c == Config::allOff ? 0.0f : 1.0f);
    const bool utility = c == Config::everything || c == Config::everythingModulated;
    for (auto* id : { ID::pitchEnabled, ID::eqEnabled, ID::widthEnabled })
        set (p, id, utility ? 1.0f : 0.0f);
    if (utility)
    {
        set (p, ID::pitchSemitones, 7.0f);
        set (p, ID::eqLowGain, 3.0f);
        set (p, ID::widthAmount, 1.4f);
        set (p, ID::widthMonoBass, 120.0f);
        set (p, ID::satFocus, 0.5f);
        set (p, ID::delayMode, 1.0f);
        set (p, ID::delayDrive, 0.5f);
        set (p, ID::reverbMode, 1.0f);
        set (p, ID::reverbLowDamp, 0.5f);
        set (p, ID::revFeedback, 0.4f);
        set (p, ID::revLowCut, 200.0f);
        set (p, ID::chorusDrive, 0.5f);
        set (p, ID::tapeScrape, 0.5f);
        set (p, ID::tapeFlux, 0.5f);
        set (p, ID::rsPreFilter, 1.0f);
    }
    if (c == Config::everythingModulated)
        for (int s = 0; s < sfx::numModSlots; ++s)
        {
            set (p, sfx::modSourceId (s), static_cast<float> (1 + s % sfx::numModSources));
            set (p, sfx::modTargetId (s), static_cast<float> (1 + s * 4));
            set (p, sfx::modAmountId (s), 0.3f);
        }
}
// Measured delay: cross-correlates band-limited noise with the output (all pedals off,
// Pitch at 0 st when on, so the output is a pure delay of the input).
int measureLag (double sr, bool pitchOn)
{
    sfx::ShobeatsAudioProcessor p;
    configure (p, Config::allOff);
    set (p, sfx::ParamID::pitchEnabled, pitchOn ? 1.0f : 0.0f);
    set (p, sfx::ParamID::pitchSemitones, 0.0f);
    p.setRateAndBufferSizeDetails (sr, 512);
    p.prepareToPlay (sr, 512);
    const auto maxLag = static_cast<int> (sr * 0.03);
    const int n = maxLag + 16384;
    std::vector<float> in (static_cast<size_t> (n)), out (static_cast<size_t> (n));
    std::mt19937 rng (5);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    float lp = 0.0f;
    for (auto& x : in)
        x = 0.4f * (lp += 0.25f * (u (rng) - lp));
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    for (int start = 0; start < n; start += 512)
    {
        const auto len = std::min (512, n - start);
        buffer.setSize (2, len, false, false, true);
        for (int i = 0; i < len; ++i)
            for (int ch = 0; ch < 2; ++ch)
                buffer.setSample (ch, i, in[static_cast<size_t> (start + i)]);
        p.processBlock (buffer, midi);
        for (int i = 0; i < len; ++i)
            out[static_cast<size_t> (start + i)] = buffer.getSample (0, i);
    }
    int best = 0;
    double bestValue = -1.0;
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
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    if (argc > 1 && std::string (argv[1]) == "--latency")
    {
        std::printf ("%8s %6s %10s %10s\n", "rate", "pitch", "reported", "measured");
        for (const double sr : { 44100.0, 48000.0, 88200.0, 96000.0 })
            for (const bool pitchOn : { false, true })
            {
                sfx::ShobeatsAudioProcessor p;
                configure (p, Config::allOff);
                set (p, sfx::ParamID::pitchEnabled, pitchOn ? 1.0f : 0.0f);
                p.setRateAndBufferSizeDetails (sr, 512);
                p.prepareToPlay (sr, 512);
                std::printf ("%8.1f %6s %10d %10d\n", sr / 1000.0, pitchOn ? "on" : "off", p.getLatencySamples(), measureLag (sr, pitchOn));
            }
        return 0;
    }
    const double seconds = argc > 1 ? std::atof (argv[1]) : 10.0;
    constexpr int block = 512;
    std::printf ("CPU: %s\n", juce::SystemStats::getCpuModel().toRawUTF8());
    std::printf ("%-28s %8s %10s %12s\n", "configuration", "rate", "% realtime", "latency");
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0 })
        for (auto c : { Config::allOff, Config::allPedals, Config::everything, Config::everythingModulated })
        {
            std::vector<double> runs;
            int latency = 0;
            for (int r = 0; r < 3; ++r)
            {
                sfx::ShobeatsAudioProcessor p;
                configure (p, c);
                p.setRateAndBufferSizeDetails (sr, block);
                p.prepareToPlay (sr, block);
                latency = p.getLatencySamples();
                juce::AudioBuffer<float> buffer (2, block);
                juce::MidiBuffer midi;
                std::mt19937 rng (1);
                std::uniform_real_distribution<float> dist (-0.5f, 0.5f);
                const auto total = static_cast<int> (seconds * sr / block);
                double elapsed = 0.0;
                for (int b = 0; b < total; ++b)
                {
                    for (int ch = 0; ch < 2; ++ch)
                        for (int i = 0; i < block; ++i)
                            buffer.setSample (ch, i, dist (rng));
                    const auto t0 = std::chrono::steady_clock::now();
                    p.processBlock (buffer, midi);
                    elapsed += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
                }
                runs.push_back (elapsed / seconds * 100.0);
            }
            std::sort (runs.begin(), runs.end());
            std::printf ("%-28s %8.1f %9.2f%% %6d smp (%.2f ms)\n", name (c), sr / 1000.0, runs[1], latency, 1000.0 * latency / sr);
        }
    return 0;
}
