#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cstring>

namespace sfx
{
// The eight effect modules. The numeric value is the module's identity in the
// chain order and in saved state, so never reorder or renumber these.
enum class EffectId
{
    saturation = 0,
    resampler,
    tape,
    chorus,
    tremolo,
    reverse,
    delay,
    reverb
};
inline constexpr int numEffects = 8;

struct EffectInfo
{
    const char* key;         // short id used in parameter IDs and state
    const char* name;        // display name
    const char* description; // one line for the UI
    const char* enabledId;   // parameter id of the on/off switch
};

inline constexpr std::array<EffectInfo, numEffects> effectInfo { {
    { "sat", "Saturation", "Drive, tone and five distortion characters", "satEnabled" },
    { "rs", "Resampler", "Sample-rate and bit-depth reduction", "rsEnabled" },
    { "tape", "Tape", "Saturation, wow, flutter, hiss and wear", "tapeEnabled" },
    { "chorus", "Chorus", "Stereo modulated delay with feedback", "chorusEnabled" },
    { "trem", "Tremolo", "Amplitude modulation, auto-pan and sync", "tremEnabled" },
    { "rev", "Reverse", "Plays recent audio backwards in segments", "revEnabled" },
    { "delay", "Delay", "Filtered stereo echo, ping-pong and sync", "delayEnabled" },
    { "reverb", "Reverb", "8-line feedback delay network", "reverbEnabled" },
} };

inline const EffectInfo& infoFor (EffectId id) { return effectInfo[static_cast<std::size_t> (id)]; }

// Stable parameter IDs. Never rename: hosts store automation and sessions by ID.
namespace ParamID
{
inline constexpr auto inputGain = "inputGain";
inline constexpr auto outputGain = "outputGain";
inline constexpr auto globalMix = "globalMix";
inline constexpr auto drift = "drift";
inline constexpr auto unstable = "unstable";

inline constexpr auto satEnabled = "satEnabled";
inline constexpr auto satDrive = "satDrive";
inline constexpr auto satTone = "satTone";
inline constexpr auto satMode = "satMode";
inline constexpr auto satOutput = "satOutput";
inline constexpr auto satMix = "satMix";

inline constexpr auto rsEnabled = "rsEnabled";
inline constexpr auto rsRate = "rsRate";
inline constexpr auto rsBits = "rsBits";
inline constexpr auto rsFilter = "rsFilter";
inline constexpr auto rsJitter = "rsJitter";
inline constexpr auto rsMix = "rsMix";

inline constexpr auto tapeEnabled = "tapeEnabled";
inline constexpr auto tapeDrive = "tapeDrive";
inline constexpr auto tapeWow = "tapeWow";
inline constexpr auto tapeFlutter = "tapeFlutter";
inline constexpr auto tapeNoise = "tapeNoise";
inline constexpr auto tapeAge = "tapeAge";
inline constexpr auto tapeMix = "tapeMix";

inline constexpr auto chorusEnabled = "chorusEnabled";
inline constexpr auto chorusRate = "chorusRate";
inline constexpr auto chorusDepth = "chorusDepth";
inline constexpr auto chorusDelay = "chorusDelay";
inline constexpr auto chorusFeedback = "chorusFeedback";
inline constexpr auto chorusWidth = "chorusWidth";
inline constexpr auto chorusMix = "chorusMix";

inline constexpr auto tremEnabled = "tremEnabled";
inline constexpr auto tremRate = "tremRate";
inline constexpr auto tremSync = "tremSync";
inline constexpr auto tremDivision = "tremDivision";
inline constexpr auto tremDepth = "tremDepth";
inline constexpr auto tremShape = "tremShape";
inline constexpr auto tremStereo = "tremStereo";

inline constexpr auto revEnabled = "revEnabled";
inline constexpr auto revTime = "revTime";
inline constexpr auto revSync = "revSync";
inline constexpr auto revDivision = "revDivision";
inline constexpr auto revPitch = "revPitch";
inline constexpr auto revMix = "revMix";

inline constexpr auto delayEnabled = "delayEnabled";
inline constexpr auto delayTime = "delayTime";
inline constexpr auto delaySync = "delaySync";
inline constexpr auto delayDivision = "delayDivision";
inline constexpr auto delayFeedback = "delayFeedback";
inline constexpr auto delayLowCut = "delayLowCut";
inline constexpr auto delayHighCut = "delayHighCut";
inline constexpr auto delayPingPong = "delayPingPong";
inline constexpr auto delayWidth = "delayWidth";
inline constexpr auto delayMix = "delayMix";

inline constexpr auto reverbEnabled = "reverbEnabled";
inline constexpr auto reverbSize = "reverbSize";
inline constexpr auto reverbDecay = "reverbDecay";
inline constexpr auto reverbDamping = "reverbDamping";
inline constexpr auto reverbPredelay = "reverbPredelay";
inline constexpr auto reverbWidth = "reverbWidth";
inline constexpr auto reverbMix = "reverbMix";

// ---- Added in 0.8 (DSP parity milestone). Every default below is neutral: a session or
// preset saved by an earlier version sounds exactly as before (see docs/FEATURE_AUDIT.md).
inline constexpr auto satFreq = "satFreq";
inline constexpr auto satFocus = "satFocus";
inline constexpr auto satBandwidth = "satBandwidth";

inline constexpr auto rsDrive = "rsDrive";
inline constexpr auto rsPreFilter = "rsPreFilter";

inline constexpr auto tapeWowRate = "tapeWowRate";
inline constexpr auto tapeFlutterRate = "tapeFlutterRate";
inline constexpr auto tapeScrape = "tapeScrape";
inline constexpr auto tapeFlux = "tapeFlux";
inline constexpr auto tapeLowCut = "tapeLowCut";

inline constexpr auto chorusWave = "chorusWave";
inline constexpr auto chorusDrive = "chorusDrive";

inline constexpr auto revFeedback = "revFeedback";
inline constexpr auto revLowCut = "revLowCut";
inline constexpr auto revHighCut = "revHighCut";

inline constexpr auto delayMode = "delayMode";
inline constexpr auto delayDrive = "delayDrive";
inline constexpr auto delayMod = "delayMod";
inline constexpr auto delayModRate = "delayModRate";
inline constexpr auto delayFreeze = "delayFreeze";

inline constexpr auto reverbMode = "reverbMode";
inline constexpr auto reverbLowDamp = "reverbLowDamp";
inline constexpr auto reverbMod = "reverbMod";

// Global utility modules (outside the reorderable chain).
inline constexpr auto pitchEnabled = "pitchEnabled";
inline constexpr auto pitchSemitones = "pitchSemitones";
inline constexpr auto pitchFine = "pitchFine";
inline constexpr auto pitchMix = "pitchMix";

inline constexpr auto eqEnabled = "eqEnabled";
inline constexpr auto eqLowFreq = "eqLowFreq";
inline constexpr auto eqLowGain = "eqLowGain";
inline constexpr auto eqMidFreq = "eqMidFreq";
inline constexpr auto eqMidGain = "eqMidGain";
inline constexpr auto eqMidQ = "eqMidQ";
inline constexpr auto eqHighFreq = "eqHighFreq";
inline constexpr auto eqHighGain = "eqHighGain";

inline constexpr auto widthEnabled = "widthEnabled";
inline constexpr auto widthAmount = "widthAmount";
inline constexpr auto widthMonoBass = "widthMonoBass";

// Modulation sources.
inline constexpr auto lfo1Shape = "lfo1Shape";
inline constexpr auto lfo1Rate = "lfo1Rate";
inline constexpr auto lfo1Sync = "lfo1Sync";
inline constexpr auto lfo1Division = "lfo1Division";
inline constexpr auto lfo1Phase = "lfo1Phase";
inline constexpr auto lfo1Unipolar = "lfo1Unipolar";
inline constexpr auto lfo1Retrigger = "lfo1Retrigger";
inline constexpr auto lfo2Shape = "lfo2Shape";
inline constexpr auto lfo2Rate = "lfo2Rate";
inline constexpr auto lfo2Sync = "lfo2Sync";
inline constexpr auto lfo2Division = "lfo2Division";
inline constexpr auto lfo2Phase = "lfo2Phase";
inline constexpr auto lfo2Unipolar = "lfo2Unipolar";
inline constexpr auto lfo2Retrigger = "lfo2Retrigger";
inline constexpr auto envAttack = "envAttack";
inline constexpr auto envRelease = "envRelease";
inline constexpr auto envGain = "envGain";
inline constexpr auto macro1 = "macro1";
inline constexpr auto macro2 = "macro2";
} // namespace ParamID

// Modulation matrix: numModSlots slots, each "source -> destination x amount".
// Slot parameter ids: mod<N>Source, mod<N>Target, mod<N>Amount (N = 1..numModSlots).
inline constexpr int numModSlots = 8;
inline constexpr std::array<const char*, 6> modSourceNames { "Off", "LFO 1", "LFO 2", "Envelope", "Macro 1", "Macro 2" };
inline constexpr int numModSources = 5; // excluding "Off"

// Destinations: only continuous parameters that are safe to move while audio plays.
// Switches, mode selectors and note divisions are deliberately excluded.
// APPEND ONLY: the index is stored in sessions and presets.
struct ModTarget
{
    const char* paramId;
    const char* name;
};
inline constexpr std::array<ModTarget, 40> modTargets { {
    { "", "None" },
    { "satDrive", "Sat Drive" }, { "satTone", "Sat Tone" }, { "satFreq", "Sat Focus Freq" }, { "satMix", "Sat Mix" },
    { "rsRate", "Rs Rate" }, { "rsBits", "Rs Bits" }, { "rsFilter", "Rs Filter" }, { "rsMix", "Rs Mix" },
    { "tapeWow", "Tape Wow" }, { "tapeFlutter", "Tape Flutter" }, { "tapeAge", "Tape Age" }, { "tapeMix", "Tape Mix" },
    { "chorusRate", "Chorus Rate" }, { "chorusDepth", "Chorus Depth" }, { "chorusMix", "Chorus Mix" },
    { "tremRate", "Trem Rate" }, { "tremDepth", "Trem Depth" },
    { "revPitch", "Rev Pitch" }, { "revFeedback", "Rev Feedback" }, { "revMix", "Rev Mix" },
    { "delayTime", "Delay Time" }, { "delayFeedback", "Delay Feedback" }, { "delayLowCut", "Delay Low Cut" },
    { "delayHighCut", "Delay High Cut" }, { "delayMix", "Delay Mix" },
    { "reverbSize", "Reverb Size" }, { "reverbDamping", "Reverb Damping" }, { "reverbWidth", "Reverb Width" }, { "reverbMix", "Reverb Mix" },
    { "eqLowGain", "EQ Low" }, { "eqMidGain", "EQ Mid" }, { "eqMidFreq", "EQ Mid Freq" }, { "eqHighGain", "EQ High" },
    { "widthAmount", "Width" }, { "pitchMix", "Pitch Mix" }, { "globalMix", "Global Mix" },
    { "rsDrive", "Rs Drive" }, { "delayDrive", "Delay Drive" }, { "chorusDrive", "Chorus Analog" },
} };

const char* modSourceId (int slot); // slot 0-based
const char* modTargetId (int slot);
const char* modAmountId (int slot);

inline constexpr int parameterVersion = 1;

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

// Every parameter id, in a fixed order (used for caching and tests).
inline constexpr std::size_t numLegacyParameters = 61; // the 0.7 set, in allParameterIds order
inline constexpr std::size_t numParameters = 61 + 57 + 3 * numModSlots;
extern const std::array<const char*, numParameters> allParameterIds;

// Lock-free read access to parameter values from the audio thread. Pointers to the
// parameters' atomic values are cached once at construction.
class ParameterReader
{
public:
    explicit ParameterReader (juce::AudioProcessorValueTreeState& state);

    // Index of a parameter id in allParameterIds, or -1.
    static int indexOf (const char* id) noexcept
    {
        // Fast path: identical pointer. Compilers are not required to merge identical
        // string literals across translation units (MSVC often does not), so fall back
        // to comparing the text. No allocation either way.
        for (std::size_t i = 0; i < allParameterIds.size(); ++i)
            if (allParameterIds[i] == id)
                return static_cast<int> (i);
        for (std::size_t i = 0; i < allParameterIds.size(); ++i)
            if (std::strcmp (allParameterIds[i], id) == 0)
                return static_cast<int> (i);
        return -1;
    }

    float get (const char* id) const noexcept
    {
        const auto i = indexOf (id);
        if (i < 0)
        {
            jassertfalse; // unknown parameter id
            return 0.0f;
        }
        const auto idx = static_cast<std::size_t> (i);
        return overridden[idx] ? overrides[idx] : values[idx]->load (std::memory_order_relaxed);
    }
    float getAt (int index) const noexcept
    {
        const auto idx = static_cast<std::size_t> (index);
        return overridden[idx] ? overrides[idx] : values[idx]->load (std::memory_order_relaxed);
    }
    float getRaw (std::size_t index) const noexcept { return values[index]->load (std::memory_order_relaxed); }

    // Modulated values (audio thread only): get() returns the override until cleared.
    void setOverride (std::size_t index, float value) noexcept
    {
        overrides[index] = value;
        overridden[index] = true;
    }
    void clearOverrides() noexcept { overridden.fill (false); }
    bool on (const char* id) const noexcept { return get (id) > 0.5f; }
    int choice (const char* id) const noexcept { return juce::roundToInt (get (id)); }

private:
    std::array<std::atomic<float>*, numParameters> values {};
    std::array<float, numParameters> overrides {};
    std::array<bool, numParameters> overridden {};
};
} // namespace sfx
