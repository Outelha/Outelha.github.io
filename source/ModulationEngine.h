#pragma once

#include "Parameters.h"
#include "dsp/Modulation.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sfx
{
// The modulation matrix (0.8): 2 LFOs, an envelope follower and 2 macros routed through
// numModSlots "source -> destination x amount" slots.
//
// Real-time behaviour
//  - Runs on the audio thread only; no locks, no allocation after construction.
//  - Costs nothing while no slot is active (isActive() == false): the processor then runs
//    exactly as before, in full blocks.
//  - While active, the processor evaluates it every controlInterval samples. Each slot adds
//    amount x source to the destination's NORMALISED value (0..1, the host's view of the
//    parameter), the sum is clamped to 0..1 and converted back. Destinations therefore
//    never leave their legal range and keep their skew; several slots on one destination add.
//  - The host still sees and automates the un-modulated base values, and presets store the
//    base values plus the slot settings, so automation and recall are unaffected.
//
// UI API (any thread, lock-free): getSourceValue() and getSlotOffset() return the latest
// values for drawing modulation rings / scopes without touching the DSP.
class ModulationEngine
{
public:
    static constexpr int controlInterval = 32;

    enum Source
    {
        off = 0,
        lfo1,
        lfo2,
        envelope,
        macro1,
        macro2,
        numSourceSlots
    };

    explicit ModulationEngine (juce::AudioProcessorValueTreeState& state);

    void prepare (double sampleRate);
    void reset() noexcept;

    // True when at least one slot has a source, a destination and a non-zero amount.
    bool isActive (const ParameterReader& p) const noexcept;

    struct Transport
    {
        double bpm = 120.0;
        bool playing = false;
        bool hasPpq = false;
        double ppq = 0.0; // song position at the start of the sub-block
    };

    // Advances the sources over 'numSamples' of input and writes the modulated values of
    // every modulated destination into 'p' as overrides (call p.clearOverrides() first).
    void process (ParameterReader& p, const float* const* input, int numChannels, int numSamples, const Transport& t) noexcept;

    float getSourceValue (int source) const noexcept { return sourceValues[static_cast<size_t> (std::clamp (source, 0, numSourceSlots - 1))].load (std::memory_order_relaxed); }
    // Normalised offset (-1..1) applied by a slot during the last update.
    float getSlotOffset (int slot) const noexcept { return slotOffsets[static_cast<size_t> (std::clamp (slot, 0, numModSlots - 1))].load (std::memory_order_relaxed); }

    // Parameter id of a destination index (modTargets), or nullptr for "None".
    static const char* targetParamId (int targetIndex) noexcept;

private:
    struct Target
    {
        int paramIndex = -1;
        juce::RangedAudioParameter* param = nullptr;
    };
    std::array<Target, modTargets.size()> targets {};
    std::array<int, numModSlots> sourceIdx {}, targetIdx {}, amountIdx {};
    std::array<int, 7> lfo1Idx {}, lfo2Idx {};
    int envAttackIdx = -1, envReleaseIdx = -1, envGainIdx = -1, macro1Idx = -1, macro2Idx = -1;

    double sampleRate = 44100.0;
    dsp::Lfo lfoA { 0x1f01u }, lfoB { 0x1f02u };
    dsp::EnvelopeFollower env;
    std::array<float, modTargets.size()> offsets {};

    std::array<std::atomic<float>, numSourceSlots> sourceValues {};
    std::array<std::atomic<float>, numModSlots> slotOffsets {};
};
} // namespace sfx
