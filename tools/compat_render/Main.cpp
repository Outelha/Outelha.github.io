// Renders every built-in preset (factory + SHOBEATS Lab) through a fresh processor with a
// deterministic test signal and writes <index>.f32 (interleaved stereo float32) plus
// <index>.state (the plugin state blob) into the output folder. Running the same tool
// built from two versions and comparing the files shows whether a change altered the sound
// of existing presets (see docs/FEATURE_AUDIT.md, "Backward compatibility").
#include "PluginProcessor.h"

#include <cstdio>
#include <cstdlib>

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;
constexpr int seconds = 4;

void fillSignal (juce::AudioBuffer<float>& b, int offset)
{
    // Decaying chord (C3 E3 G3 B3) restarted every second, plus a click every 250 ms.
    const float freqs[] = { 130.81f, 164.81f, 196.0f, 246.94f };
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const auto n = offset + i;
        const auto t = static_cast<float> (n % 48000) / static_cast<float> (sampleRate);
        float s = 0.0f;
        for (auto f : freqs)
            s += 0.12f * std::sin (juce::MathConstants<float>::twoPi * f * t) * std::exp (-2.5f * t);
        if (n % 12000 == 0)
            s += 0.5f;
        b.setSample (0, i, s);
        b.setSample (1, i, 0.8f * s);
    }
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf (stderr, "usage: shobeats_compat_render <output folder>\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juce;
    const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    out.createDirectory();

    int count = 0;
    {
        sfx::ShobeatsAudioProcessor probe;
        count = probe.getPresetManager().getNumBuiltInPresets();
    }
    // Optional: <index> [paramId=value ...] renders only that preset, with overrides (for bisecting).
    const int onlyIndex = argc > 2 ? std::atoi (argv[2]) : -2;
    for (int index = -1; index < count; ++index) // -1 = default state (no preset)
    {
        if (onlyIndex != -2 && index != onlyIndex)
            continue;
        sfx::ShobeatsAudioProcessor p;
        auto& manager = p.getPresetManager();
        juce::String name = "default";
        if (index >= 0)
        {
            const auto& preset = manager.getPresets()[static_cast<size_t> (index)];
            preset.applyTo (p.getState(), p.getChainOrder());
            name = preset.category + " / " + preset.name;
        }
        for (int a = 3; a < argc; ++a)
        {
            const juce::String arg (argv[a]);
            if (auto* param = p.getState().getParameter (arg.upToFirstOccurrenceOf ("=", false, false)))
                param->setValueNotifyingHost (param->convertTo0to1 (arg.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
        }
        p.setFallbackBpm (120.0);
        p.setRateAndBufferSizeDetails (sampleRate, blockSize);
        p.prepareToPlay (sampleRate, blockSize);

        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        juce::MemoryOutputStream audio;
        for (int pos = 0; pos < static_cast<int> (sampleRate) * seconds; pos += blockSize)
        {
            fillSignal (buffer, pos);
            p.processBlock (buffer, midi);
            for (int i = 0; i < blockSize; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    audio.writeFloat (buffer.getSample (ch, i));
        }
        const auto stem = juce::String (index + 1).paddedLeft ('0', 4);
        out.getChildFile (stem + ".f32").replaceWithData (audio.getData(), audio.getDataSize());
        juce::MemoryBlock state;
        p.getStateInformation (state);
        out.getChildFile (stem + ".state").replaceWithData (state.getData(), state.getSize());
        out.getChildFile (stem + ".txt").replaceWithText (name);
    }
    std::printf ("rendered %d presets + default into %s\n", count, out.getFullPathName().toRawUTF8());
    return 0;
}
