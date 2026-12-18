#include "Parameters.h"

#include <cstdio>

#include "dsp/Chorus.h"
#include "dsp/Modulation.h"
#include "dsp/Utility.h"
#include "dsp/Delay.h"
#include "dsp/Resampler.h"
#include "dsp/Reverb.h"
#include "dsp/Reverse.h"
#include "dsp/Saturation.h"
#include "dsp/Tape.h"
#include "dsp/Tremolo.h"

namespace sfx
{
namespace
{
// Slot ids are built once into static storage (no allocation after start-up).
struct SlotIds
{
    std::array<std::array<char, 16>, numModSlots> source {}, target {}, amount {};
    SlotIds()
    {
        for (int i = 0; i < numModSlots; ++i)
        {
            std::snprintf (source[static_cast<size_t> (i)].data(), 16, "mod%dSource", i + 1);
            std::snprintf (target[static_cast<size_t> (i)].data(), 16, "mod%dTarget", i + 1);
            std::snprintf (amount[static_cast<size_t> (i)].data(), 16, "mod%dAmount", i + 1);
        }
    }
};
const SlotIds& slotIds()
{
    static const SlotIds ids;
    return ids;
}
} // namespace

const char* modSourceId (int slot) { return slotIds().source[static_cast<size_t> (slot)].data(); }
const char* modTargetId (int slot) { return slotIds().target[static_cast<size_t> (slot)].data(); }
const char* modAmountId (int slot) { return slotIds().amount[static_cast<size_t> (slot)].data(); }

const std::array<const char*, numParameters> allParameterIds {
    ParamID::inputGain, ParamID::outputGain, ParamID::globalMix, ParamID::drift, ParamID::unstable,
    ParamID::satEnabled, ParamID::satDrive, ParamID::satTone, ParamID::satMode, ParamID::satOutput, ParamID::satMix,
    ParamID::rsEnabled, ParamID::rsRate, ParamID::rsBits, ParamID::rsFilter, ParamID::rsJitter, ParamID::rsMix,
    ParamID::tapeEnabled, ParamID::tapeDrive, ParamID::tapeWow, ParamID::tapeFlutter, ParamID::tapeNoise, ParamID::tapeAge, ParamID::tapeMix,
    ParamID::chorusEnabled, ParamID::chorusRate, ParamID::chorusDepth, ParamID::chorusDelay, ParamID::chorusFeedback, ParamID::chorusWidth, ParamID::chorusMix,
    ParamID::tremEnabled, ParamID::tremRate, ParamID::tremSync, ParamID::tremDivision, ParamID::tremDepth, ParamID::tremShape, ParamID::tremStereo,
    ParamID::revEnabled, ParamID::revTime, ParamID::revSync, ParamID::revDivision, ParamID::revPitch, ParamID::revMix,
    ParamID::delayEnabled, ParamID::delayTime, ParamID::delaySync, ParamID::delayDivision, ParamID::delayFeedback,
    ParamID::delayLowCut, ParamID::delayHighCut, ParamID::delayPingPong, ParamID::delayWidth, ParamID::delayMix,
    ParamID::reverbEnabled, ParamID::reverbSize, ParamID::reverbDecay, ParamID::reverbDamping, ParamID::reverbPredelay,
    ParamID::reverbWidth, ParamID::reverbMix,
    // 0.8
    ParamID::satFreq, ParamID::satFocus, ParamID::satBandwidth,
    ParamID::rsDrive, ParamID::rsPreFilter,
    ParamID::tapeWowRate, ParamID::tapeFlutterRate, ParamID::tapeScrape, ParamID::tapeFlux, ParamID::tapeLowCut,
    ParamID::chorusWave, ParamID::chorusDrive,
    ParamID::revFeedback, ParamID::revLowCut, ParamID::revHighCut,
    ParamID::delayMode, ParamID::delayDrive, ParamID::delayMod, ParamID::delayModRate, ParamID::delayFreeze,
    ParamID::reverbMode, ParamID::reverbLowDamp, ParamID::reverbMod,
    ParamID::pitchEnabled, ParamID::pitchSemitones, ParamID::pitchFine, ParamID::pitchMix,
    ParamID::eqEnabled, ParamID::eqLowFreq, ParamID::eqLowGain, ParamID::eqMidFreq, ParamID::eqMidGain, ParamID::eqMidQ,
    ParamID::eqHighFreq, ParamID::eqHighGain,
    ParamID::widthEnabled, ParamID::widthAmount, ParamID::widthMonoBass,
    ParamID::lfo1Shape, ParamID::lfo1Rate, ParamID::lfo1Sync, ParamID::lfo1Division, ParamID::lfo1Phase, ParamID::lfo1Unipolar, ParamID::lfo1Retrigger,
    ParamID::lfo2Shape, ParamID::lfo2Rate, ParamID::lfo2Sync, ParamID::lfo2Division, ParamID::lfo2Phase, ParamID::lfo2Unipolar, ParamID::lfo2Retrigger,
    ParamID::envAttack, ParamID::envRelease, ParamID::envGain, ParamID::macro1, ParamID::macro2,
    modSourceId (0), modTargetId (0), modAmountId (0), modSourceId (1), modTargetId (1), modAmountId (1),
    modSourceId (2), modTargetId (2), modAmountId (2), modSourceId (3), modTargetId (3), modAmountId (3),
    modSourceId (4), modTargetId (4), modAmountId (4), modSourceId (5), modTargetId (5), modAmountId (5),
    modSourceId (6), modTargetId (6), modAmountId (6), modSourceId (7), modTargetId (7), modAmountId (7),
};

ParameterReader::ParameterReader (juce::AudioProcessorValueTreeState& state)
{
    for (std::size_t i = 0; i < allParameterIds.size(); ++i)
    {
        values[i] = state.getRawParameterValue (allParameterIds[i]);
        jassert (values[i] != nullptr);
    }
}

namespace
{
using namespace juce;
using Attributes = AudioParameterFloatAttributes;

ParameterID pid (const char* id) { return { id, parameterVersion }; }

NormalisableRange<float> range (float min, float max, float interval = 0.0f) { return { min, max, interval }; }

NormalisableRange<float> skewed (float min, float max, float centre, float interval = 0.0f)
{
    NormalisableRange<float> r { min, max, interval };
    r.setSkewForCentre (centre);
    return r;
}

String trimmed (float v, int decimals) { return String (v, decimals); }

Attributes decibels()
{
    return Attributes {}
        .withLabel ("dB")
        .withStringFromValueFunction ([] (float v, int) { return (v > 0.0f ? "+" : "") + trimmed (v, 1) + " dB"; })
        .withValueFromStringFunction ([] (const String& s) { return s.retainCharacters ("-+0123456789.").getFloatValue(); });
}

Attributes percent()
{
    return Attributes {}
        .withLabel ("%")
        .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })
        .withValueFromStringFunction ([] (const String& s) { return s.retainCharacters ("-0123456789.").getFloatValue() / 100.0f; });
}

Attributes bipolarPercent()
{
    return Attributes {}
        .withLabel ("%")
        .withStringFromValueFunction ([] (float v, int) {
            const auto p = roundToInt (v * 100.0f);
            return (p > 0 ? "+" : "") + String (p) + " %";
        })
        .withValueFromStringFunction ([] (const String& s) { return s.retainCharacters ("-+0123456789.").getFloatValue() / 100.0f; });
}

Attributes unit (const String& u, int decimals)
{
    return Attributes {}
        .withLabel (u)
        .withStringFromValueFunction ([u, decimals] (float v, int) { return trimmed (v, decimals) + " " + u; })
        .withValueFromStringFunction ([] (const String& s) { return s.retainCharacters ("-0123456789.").getFloatValue(); });
}

Attributes hertz()
{
    return Attributes {}
        .withLabel ("Hz")
        .withStringFromValueFunction ([] (float v, int) {
            return v >= 1000.0f ? trimmed (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : String (roundToInt (v)) + " Hz";
        })
        .withValueFromStringFunction ([] (const String& s) {
            auto v = s.retainCharacters ("0123456789.").getFloatValue();
            return s.containsIgnoreCase ("k") ? v * 1000.0f : v;
        });
}

Attributes milliseconds()
{
    return Attributes {}
        .withLabel ("ms")
        .withStringFromValueFunction ([] (float v, int) {
            return v >= 1000.0f ? trimmed (v / 1000.0f, 2) + " s" : String (v, v < 10.0f ? 1 : 0) + " ms";
        })
        .withValueFromStringFunction ([] (const String& s) {
            auto v = s.retainCharacters ("0123456789.").getFloatValue();
            return s.endsWithIgnoreCase (" s") ? v * 1000.0f : v;
        });
}

Attributes semitones()
{
    return Attributes {}
        .withLabel ("st")
        .withStringFromValueFunction ([] (float v, int) { return (v > 0.0f ? "+" : "") + trimmed (v, 1) + " st"; })
        .withValueFromStringFunction ([] (const String& s) { return s.retainCharacters ("-+0123456789.").getFloatValue(); });
}

StringArray divisionChoices()
{
    StringArray names;
    for (auto* n : dsp::divisionNames)
        names.add (n);
    return names;
}

void addFloat (AudioProcessorParameterGroup& g, const char* id, const String& name, NormalisableRange<float> r, float def, Attributes a)
{
    g.addChild (std::make_unique<AudioParameterFloat> (pid (id), name, r, def, a));
}
void addBool (AudioProcessorParameterGroup& g, const char* id, const String& name, bool def)
{
    g.addChild (std::make_unique<AudioParameterBool> (pid (id), name, def));
}
void addChoice (AudioProcessorParameterGroup& g, const char* id, const String& name, const StringArray& choices, int def)
{
    g.addChild (std::make_unique<AudioParameterChoice> (pid (id), name, choices, def));
}

std::unique_ptr<AudioProcessorParameterGroup> group (const char* key, const String& name)
{
    return std::make_unique<AudioProcessorParameterGroup> (key, name, " | ");
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto global = group ("global", "Global");
    addFloat (*global, ParamID::inputGain, "Input", range (-24.0f, 24.0f, 0.01f), 0.0f, decibels());
    addFloat (*global, ParamID::globalMix, "Global Mix", range (0.0f, 1.0f, 0.001f), 1.0f, percent());
    addFloat (*global, ParamID::outputGain, "Output", range (-24.0f, 24.0f, 0.01f), 0.0f, decibels());
    // Analog movement: affects every active effect (see each effect's setMovement()).
    addFloat (*global, ParamID::drift, "Drift", range (0.0f, 1.0f, 0.001f), 0.0f, percent());
    addFloat (*global, ParamID::unstable, "Unstable", range (0.0f, 1.0f, 0.001f), 0.0f, percent());
    layout.add (std::move (global));

    // All effects start switched off: a new instance is transparent until you choose a sound.
    auto sat = group ("saturation", "Saturation");
    addBool (*sat, ParamID::satEnabled, "Saturation On", false);
    addFloat (*sat, ParamID::satDrive, "Sat Drive", range (dsp::Saturation::minDriveDb, dsp::Saturation::maxDriveDb, 0.01f), 12.0f, decibels());
    addFloat (*sat, ParamID::satTone, "Sat Tone", range (-1.0f, 1.0f, 0.001f), 0.0f, bipolarPercent());
    addChoice (*sat, ParamID::satMode, "Sat Character", { "Soft", "Warm", "Hard", "Fuzz", "Fold" }, 0);
    addFloat (*sat, ParamID::satOutput, "Sat Output", range (dsp::Saturation::minOutputDb, dsp::Saturation::maxOutputDb, 0.01f), 0.0f, decibels());
    addFloat (*sat, ParamID::satMix, "Sat Mix", range (0.0f, 1.0f, 0.001f), 1.0f, percent());
    addFloat (*sat, ParamID::satFreq, "Sat Focus Freq", skewed (dsp::Saturation::minFocusHz, dsp::Saturation::maxFocusHz, 800.0f, 1.0f), 1000.0f, hertz());
    addFloat (*sat, ParamID::satFocus, "Sat Focus", range (0.0f, 1.0f, 0.001f), 0.0f, percent());
    addFloat (*sat, ParamID::satBandwidth, "Sat Focus Width", range (dsp::Saturation::minBandwidth, dsp::Saturation::maxBandwidth, 0.01f), 1.5f, unit ("oct", 2));
    layout.add (std::move (sat));

    auto rs = group ("resampler", "Resampler");
    addBool (*rs, ParamID::rsEnabled, "Resampler On", false);
    addFloat (*rs, ParamID::rsRate, "Rs Rate", skewed (dsp::Resampler::minRateHz, dsp::Resampler::maxRateHz, 8000.0f, 1.0f), 11025.0f, hertz());
    addFloat (*rs, ParamID::rsBits, "Rs Bits", range (dsp::Resampler::minBits, dsp::Resampler::maxBits, 0.01f), 10.0f, unit ("bit", 1));
    addFloat (*rs, ParamID::rsFilter, "Rs Filter", skewed (dsp::Resampler::minFilterHz, dsp::Resampler::maxFilterHz, 3000.0f, 1.0f), 9000.0f, hertz());
    addFloat (*rs, ParamID::rsJitter, "Rs Jitter", range (0.0f, 1.0f, 0.001f), 0.0f, percent());
    addFloat (*rs, ParamID::rsMix, "Rs Mix", range (0.0f, 1.0f, 0.001f), 1.0f, percent());
    addFloat (*rs, ParamID::rsDrive, "Rs Drive", range (0.0f, dsp::Resampler::maxDriveDb, 0.01f), 0.0f, decibels());
    addBool (*rs, ParamID::rsPreFilter, "Rs Anti-Alias", false);
    layout.add (std::move (rs));

    auto tape = group ("tape", "Tape");
    addBool (*tape, ParamID::tapeEnabled, "Tape On", false);
    addFloat (*tape, ParamID::tapeDrive, "Tape Drive", range (0.0f, dsp::Tape::maxDriveDb, 0.01f), 6.0f, decibels());
    addFloat (*tape, ParamID::tapeWow, "Tape Wow", range (0.0f, 1.0f, 0.001f), 0.3f, percent());
    addFloat (*tape, ParamID::tapeFlutter, "Tape Flutter", range (0.0f, 1.0f, 0.001f), 0.2f, percent());
    addFloat (*tape, ParamID::tapeNoise, "Tape Noise", range (0.0f, 1.0f, 0.001f), 0.1f, percent());
    addFloat (*tape, ParamID::tapeAge, "Tape Age", range (0.0f, 1.0f, 0.001f), 0.25f, percent());
    addFloat (*tape, ParamID::tapeMix, "Tape Mix", range (0.0f, 1.0f, 0.001f), 1.0f, percent());
    addFloat (*tape, ParamID::tapeWowRate, "Tape Wow Rate", skewed (dsp::Tape::minWowRateHz, dsp::Tape::maxWowRateHz, 0.55f, 0.001f), 0.55f, unit ("Hz", 2));
    addFloat (*tape, ParamID::tapeFlutterRate, "Tape Flutter Rate", skewed (dsp::Tape::minFlutterRateHz, dsp::Tape::maxFlutterRateHz, 6.5f, 0.01f), 6.5f, unit ("Hz", 1));
    addFloat (*tape, ParamID::tapeScrape, "Tape Scrape", range (0.0f, 1.0f, 0.001f), 0.0f, percent());
    addFloat (*tape, ParamID::tapeFlux, "Tape Flux", range (0.0f, 1.0f, 0.001f), 0.0f, percent());
    addFloat (*tape, ParamID::tapeLowCut, "Tape Low Cut", skewed (dsp::Tape::minLowCutHz, dsp::Tape::maxLowCutHz, 80.0f, 1.0f), 20.0f, hertz());
    layout.add (std::move (tape));

    auto chorus = group ("chorus", "Chorus");
    addBool (*chorus, ParamID::chorusEnabled, "Chorus On", false);
    addFloat (*chorus, ParamID::chorusRate, "Chorus Rate", skewed (dsp::Chorus::minRateHz, dsp::Chorus::maxRateHz, 0.8f, 0.001f), 0.8f, unit ("Hz", 2));
    addFloat (*chorus, ParamID::chorusDepth, "Chorus Depth", range (0.0f, 1.0f, 0.001f), 0.5f, percent());
    addFloat (*chorus, ParamID::chorusDelay, "Chorus Delay", range (dsp::Chorus::minDelayMs, dsp::Chorus::maxDelayMs, 0.01f), 12.0f, unit ("ms", 1));
    addFloat (*chorus, ParamID::chorusFeedback, "Chorus Feedback", range (0.0f, dsp::Chorus::maxFeedback, 0.001f), 0.0f, percent());
    addFloat (*chorus, ParamID::chorusWidth, "Chorus Width", range (0.0f, 1.0f, 0.001f), 1.0f, percent());
    addFloat (*chorus, ParamID::chorusMix, "Chorus Mix", range (0.0f, 1.0f, 0.001f), 0.5f, percent());
    addChoice (*chorus, ParamID::chorusWave, "Chorus Waveform", { "Sine", "Triangle" }, 0);
    addFloat (*chorus, ParamID::chorusDrive, "Chorus Analog", range (0.0f, 1.0f, 0.001f), 0.0f, percent());
    layout.add (std::move (chorus));

    auto trem = group ("tremolo", "Tremolo");
    addBool (*trem, ParamID::tremEnabled, "Tremolo On", false);
    addFloat (*trem, ParamID::tremRate, "Trem Rate", skewed (dsp::Tremolo::minRateHz, dsp::Tremolo::maxRateHz, 4.0f, 0.001f), 4.0f, unit ("Hz", 2));
    addBool (*trem, ParamID::tremSync, "Trem Sync", false);
    addChoice (*trem, ParamID::tremDivision, "Trem Division", divisionChoices(), 7);
    addFloat (*trem, ParamID::tremDepth, "Trem Depth", range (0.0f, 1.0f, 0.001f), 0.6f, percent());
    addChoice (*trem, ParamID::tremShape, "Trem Shape", { "Sine", "Triangle", "Square", "Saw" }, 0);
    addFloat (*trem, ParamID::tremStereo, "Trem Stereo", range (0.0f, 1.0f, 0.001f), 0.0f, percent());
    layout.add (std::move (trem));

    auto rev = group ("reverse", "Reverse");
    addBool (*rev, ParamID::revEnabled, "Reverse On", false);
    addFloat (*rev, ParamID::revTime, "Rev Time", skewed (dsp::Reverse::minTimeMs, dsp::Reverse::maxTimeMs, 500.0f, 0.1f), 500.0f, milliseconds());
    addBool (*rev, ParamID::revSync, "Rev Sync", false);
    addChoice (*rev, ParamID::revDivision, "Rev Division", divisionChoices(), 4);
    addFloat (*rev, ParamID::revPitch, "Rev Pitch", range (dsp::Reverse::minPitch, dsp::Reverse::maxPitch, 0.01f), 0.0f, semitones());
    addFloat (*rev, ParamID::revMix, "Rev Mix", range (0.0f, 1.0f, 0.001f), 0.5f, percent());
    addFloat (*rev, ParamID::revFeedback, "Rev Feedback", range (0.0f, dsp::Reverse::maxFeedback, 0.001f), 0.0f, percent());
    addFloat (*rev, ParamID::revLowCut, "Rev Low Cut", skewed (dsp::Reverse::minLowCutHz, dsp::Reverse::maxLowCutHz, 200.0f, 1.0f), 20.0f, hertz());
    addFloat (*rev, ParamID::revHighCut, "Rev High Cut", skewed (dsp::Reverse::minHighCutHz, dsp::Reverse::maxHighCutHz, 6000.0f, 1.0f), 20000.0f, hertz());
    layout.add (std::move (rev));

    auto delay = group ("delay", "Delay");
    addBool (*delay, ParamID::delayEnabled, "Delay On", false);
    addFloat (*delay, ParamID::delayTime, "Delay Time", skewed (dsp::Delay::minTimeMs, dsp::Delay::maxTimeMs, 300.0f, 0.1f), 375.0f, milliseconds());
    addBool (*delay, ParamID::delaySync, "Delay Sync", true);
    addChoice (*delay, ParamID::delayDivision, "Delay Division", divisionChoices(), 7);
    addFloat (*delay, ParamID::delayFeedback, "Delay Feedback", range (0.0f, dsp::Delay::maxFeedback, 0.001f), 0.4f, percent());
    addFloat (*delay, ParamID::delayLowCut, "Delay Low Cut", skewed (20.0f, 2000.0f, 200.0f, 1.0f), 120.0f, hertz());
    addFloat (*delay, ParamID::delayHighCut, "Delay High Cut", skewed (1000.0f, 20000.0f, 6000.0f, 1.0f), 8000.0f, hertz());
    addBool (*delay, ParamID::delayPingPong, "Delay Ping-Pong", false);
    addFloat (*delay, ParamID::delayWidth, "Delay Width", range (0.0f, 1.0f, 0.001f), 1.0f, percent());
    addFloat (*delay, ParamID::delayMix, "Delay Mix", range (0.0f, 1.0f, 0.001f), 0.3f, percent());
    addChoice (*delay, ParamID::delayMode, "Delay Character", { "Digital", "Tape", "Analog" }, 0);
    addFloat (*delay, ParamID::delayDrive, "Delay Drive", range (0.0f, 1.0f, 0.001f), 0.0f, percent());
    addFloat (*delay, ParamID::delayMod, "Delay Mod", range (0.0f, 1.0f, 0.001f), 0.0f, percent());
    addFloat (*delay, ParamID::delayModRate, "Delay Mod Rate", skewed (dsp::Delay::minModRateHz, dsp::Delay::maxModRateHz, 0.6f, 0.001f), 0.5f, unit ("Hz", 2));
    addBool (*delay, ParamID::delayFreeze, "Delay Freeze", false);
    layout.add (std::move (delay));

    auto reverb = group ("reverb", "Reverb");
    addBool (*reverb, ParamID::reverbEnabled, "Reverb On", false);
    addFloat (*reverb, ParamID::reverbSize, "Reverb Size", range (0.0f, 1.0f, 0.001f), 0.6f, percent());
    addFloat (*reverb, ParamID::reverbDecay, "Reverb Decay", skewed (dsp::Reverb::minDecaySeconds, dsp::Reverb::maxDecaySeconds, 2.5f, 0.01f), 2.5f,
              Attributes {}.withLabel ("s").withStringFromValueFunction ([] (float v, int) { return String (v, v < 10.0f ? 2 : 1) + " s"; })
                  .withValueFromStringFunction ([] (const String& s) { return s.retainCharacters ("0123456789.").getFloatValue(); }));
    addFloat (*reverb, ParamID::reverbDamping, "Reverb Damping", range (0.0f, 1.0f, 0.001f), 0.4f, percent());
    addFloat (*reverb, ParamID::reverbPredelay, "Reverb Pre-Delay", skewed (0.0f, dsp::Reverb::maxPredelayMs, 40.0f, 0.1f), 20.0f, milliseconds());
    addFloat (*reverb, ParamID::reverbWidth, "Reverb Width", range (0.0f, 1.0f, 0.001f), 1.0f, percent());
    addFloat (*reverb, ParamID::reverbMix, "Reverb Mix", range (0.0f, 1.0f, 0.001f), 0.3f, percent());
    addChoice (*reverb, ParamID::reverbMode, "Reverb Character", { "Classic", "Room", "Plate" }, 0);
    addFloat (*reverb, ParamID::reverbLowDamp, "Reverb Low Damping", range (0.0f, 1.0f, 0.001f), 0.0f, percent());
    addFloat (*reverb, ParamID::reverbMod, "Reverb Modulation", range (0.0f, 1.0f, 0.001f), 0.25f, percent());
    layout.add (std::move (reverb));

    // ---- Global utility modules (0.8).
    auto pitch = group ("pitch", "Pitch");
    addBool (*pitch, ParamID::pitchEnabled, "Pitch On", false);
    addFloat (*pitch, ParamID::pitchSemitones, "Pitch Shift", range (dsp::PitchShifter::minSemitones, dsp::PitchShifter::maxSemitones, 1.0f), 0.0f, semitones());
    addFloat (*pitch, ParamID::pitchFine, "Pitch Fine", range (-dsp::PitchShifter::maxFineCents, dsp::PitchShifter::maxFineCents, 0.1f), 0.0f, unit ("ct", 0));
    addFloat (*pitch, ParamID::pitchMix, "Pitch Mix", range (0.0f, 1.0f, 0.001f), 1.0f, percent());
    layout.add (std::move (pitch));

    auto eq = group ("eq", "EQ");
    addBool (*eq, ParamID::eqEnabled, "EQ On", false);
    addFloat (*eq, ParamID::eqLowFreq, "EQ Low Freq", skewed (dsp::Equalizer::minLowHz, dsp::Equalizer::maxLowHz, 120.0f, 1.0f), 120.0f, hertz());
    addFloat (*eq, ParamID::eqLowGain, "EQ Low Gain", range (-dsp::Equalizer::maxGainDb, dsp::Equalizer::maxGainDb, 0.01f), 0.0f, decibels());
    addFloat (*eq, ParamID::eqMidFreq, "EQ Mid Freq", skewed (dsp::Equalizer::minMidHz, dsp::Equalizer::maxMidHz, 1000.0f, 1.0f), 1000.0f, hertz());
    addFloat (*eq, ParamID::eqMidGain, "EQ Mid Gain", range (-dsp::Equalizer::maxGainDb, dsp::Equalizer::maxGainDb, 0.01f), 0.0f, decibels());
    addFloat (*eq, ParamID::eqMidQ, "EQ Mid Q", skewed (dsp::Equalizer::minQ, dsp::Equalizer::maxQ, 1.0f, 0.01f), 0.9f, unit ("Q", 2));
    addFloat (*eq, ParamID::eqHighFreq, "EQ High Freq", skewed (dsp::Equalizer::minHighHz, dsp::Equalizer::maxHighHz, 6000.0f, 1.0f), 6000.0f, hertz());
    addFloat (*eq, ParamID::eqHighGain, "EQ High Gain", range (-dsp::Equalizer::maxGainDb, dsp::Equalizer::maxGainDb, 0.01f), 0.0f, decibels());
    layout.add (std::move (eq));

    auto width = group ("width", "Stereo Width");
    addBool (*width, ParamID::widthEnabled, "Width On", false);
    addFloat (*width, ParamID::widthAmount, "Width", range (0.0f, dsp::StereoWidth::maxWidth, 0.001f), 1.0f, percent());
    addFloat (*width, ParamID::widthMonoBass, "Mono Bass", range (0.0f, dsp::StereoWidth::maxMonoBassHz, 1.0f), 0.0f,
              Attributes {}.withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return v < 20.0f ? String ("Off") : String (roundToInt (v)) + " Hz"; })
                  .withValueFromStringFunction ([] (const String& s) { return s.retainCharacters ("0123456789.").getFloatValue(); }));
    layout.add (std::move (width));

    // ---- Modulation (0.8).
    auto mod = group ("modulation", "Modulation");
    const StringArray lfoShapes { "Sine", "Triangle", "Square", "Saw Up", "Saw Down", "Random", "Smooth Random" };
    auto addLfo = [&] (const char* shapeId, const char* rateId, const char* syncId, const char* divId, const char* phaseId,
                       const char* uniId, const char* retrigId, const String& n) {
        addChoice (*mod, shapeId, n + " Shape", lfoShapes, 0);
        addFloat (*mod, rateId, n + " Rate", skewed (dsp::Lfo::minRateHz, dsp::Lfo::maxRateHz, 1.0f, 0.001f), 1.0f, unit ("Hz", 2));
        addBool (*mod, syncId, n + " Sync", false);
        addChoice (*mod, divId, n + " Division", divisionChoices(), 4);
        addFloat (*mod, phaseId, n + " Phase", range (0.0f, 1.0f, 0.001f), 0.0f, unit ("deg", 0).withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 360.0f)) + " deg"; }).withValueFromStringFunction ([] (const String& s) { return s.retainCharacters ("0123456789.").getFloatValue() / 360.0f; }));
        addBool (*mod, uniId, n + " Unipolar", false);
        addBool (*mod, retrigId, n + " Retrigger", false);
    };
    addLfo (ParamID::lfo1Shape, ParamID::lfo1Rate, ParamID::lfo1Sync, ParamID::lfo1Division, ParamID::lfo1Phase, ParamID::lfo1Unipolar, ParamID::lfo1Retrigger, "LFO 1");
    addLfo (ParamID::lfo2Shape, ParamID::lfo2Rate, ParamID::lfo2Sync, ParamID::lfo2Division, ParamID::lfo2Phase, ParamID::lfo2Unipolar, ParamID::lfo2Retrigger, "LFO 2");
    addFloat (*mod, ParamID::envAttack, "Env Attack", skewed (dsp::EnvelopeFollower::minAttackMs, dsp::EnvelopeFollower::maxAttackMs, 15.0f, 0.1f), 10.0f, milliseconds());
    addFloat (*mod, ParamID::envRelease, "Env Release", skewed (dsp::EnvelopeFollower::minReleaseMs, dsp::EnvelopeFollower::maxReleaseMs, 300.0f, 1.0f), 250.0f, milliseconds());
    addFloat (*mod, ParamID::envGain, "Env Sensitivity", range (0.0f, dsp::EnvelopeFollower::maxGainDb, 0.01f), 0.0f, decibels());
    addFloat (*mod, ParamID::macro1, "Macro 1", range (0.0f, 1.0f, 0.001f), 0.0f, percent());
    addFloat (*mod, ParamID::macro2, "Macro 2", range (0.0f, 1.0f, 0.001f), 0.0f, percent());

    StringArray sources, targets;
    for (auto* n : modSourceNames)
        sources.add (n);
    for (const auto& t : modTargets)
        targets.add (t.name);
    for (int i = 0; i < numModSlots; ++i)
    {
        const auto n = "Mod " + String (i + 1);
        addChoice (*mod, modSourceId (i), n + " Source", sources, 0);
        addChoice (*mod, modTargetId (i), n + " Target", targets, 0);
        addFloat (*mod, modAmountId (i), n + " Amount", range (-1.0f, 1.0f, 0.001f), 0.0f, bipolarPercent());
    }
    layout.add (std::move (mod));

    return layout;
}
} // namespace sfx
