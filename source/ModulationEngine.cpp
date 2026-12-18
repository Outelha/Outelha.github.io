#include "ModulationEngine.h"

namespace sfx
{
namespace
{
int indexChecked (const char* id)
{
    const auto i = ParameterReader::indexOf (id);
    jassert (i >= 0);
    return i;
}
} // namespace

const char* ModulationEngine::targetParamId (int targetIndex) noexcept
{
    if (targetIndex <= 0 || targetIndex >= static_cast<int> (modTargets.size()))
        return nullptr;
    return modTargets[static_cast<size_t> (targetIndex)].paramId;
}

ModulationEngine::ModulationEngine (juce::AudioProcessorValueTreeState& state)
{
    for (size_t t = 1; t < modTargets.size(); ++t)
    {
        targets[t].paramIndex = indexChecked (modTargets[t].paramId);
        targets[t].param = state.getParameter (modTargets[t].paramId);
        jassert (targets[t].param != nullptr);
    }
    for (int s = 0; s < numModSlots; ++s)
    {
        sourceIdx[static_cast<size_t> (s)] = indexChecked (modSourceId (s));
        targetIdx[static_cast<size_t> (s)] = indexChecked (modTargetId (s));
        amountIdx[static_cast<size_t> (s)] = indexChecked (modAmountId (s));
    }
    lfo1Idx = { indexChecked (ParamID::lfo1Shape), indexChecked (ParamID::lfo1Rate), indexChecked (ParamID::lfo1Sync), indexChecked (ParamID::lfo1Division),
                indexChecked (ParamID::lfo1Phase), indexChecked (ParamID::lfo1Unipolar), indexChecked (ParamID::lfo1Retrigger) };
    lfo2Idx = { indexChecked (ParamID::lfo2Shape), indexChecked (ParamID::lfo2Rate), indexChecked (ParamID::lfo2Sync), indexChecked (ParamID::lfo2Division),
                indexChecked (ParamID::lfo2Phase), indexChecked (ParamID::lfo2Unipolar), indexChecked (ParamID::lfo2Retrigger) };
    envAttackIdx = indexChecked (ParamID::envAttack);
    envReleaseIdx = indexChecked (ParamID::envRelease);
    envGainIdx = indexChecked (ParamID::envGain);
    macro1Idx = indexChecked (ParamID::macro1);
    macro2Idx = indexChecked (ParamID::macro2);
}

void ModulationEngine::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    env.prepare (sampleRate);
    reset();
}

void ModulationEngine::reset() noexcept
{
    lfoA.reset();
    lfoB.reset();
    env.reset();
    for (auto& v : sourceValues)
        v.store (0.0f, std::memory_order_relaxed);
    for (auto& v : slotOffsets)
        v.store (0.0f, std::memory_order_relaxed);
}

bool ModulationEngine::isActive (const ParameterReader& p) const noexcept
{
    for (int s = 0; s < numModSlots; ++s)
    {
        const auto i = static_cast<size_t> (s);
        if (juce::roundToInt (p.getRaw (static_cast<size_t> (sourceIdx[i]))) != off
            && juce::roundToInt (p.getRaw (static_cast<size_t> (targetIdx[i]))) > 0
            && std::abs (p.getRaw (static_cast<size_t> (amountIdx[i]))) > 1.0e-4f)
            return true;
    }
    return false;
}

void ModulationEngine::process (ParameterReader& p, const float* const* input, int numChannels, int numSamples, const Transport& t) noexcept
{
    auto raw = [&p] (int idx) { return p.getRaw (static_cast<size_t> (idx)); };
    auto lfoParams = [&] (const std::array<int, 7>& idx) {
        dsp::Lfo::Parameters lp;
        lp.shape = static_cast<dsp::Lfo::Shape> (std::clamp (juce::roundToInt (raw (idx[0])), 0, dsp::Lfo::numShapes - 1));
        lp.rateHz = raw (idx[1]);
        lp.sync = raw (idx[2]) > 0.5f;
        lp.division = juce::roundToInt (raw (idx[3]));
        lp.phaseOffset = raw (idx[4]);
        lp.unipolar = raw (idx[5]) > 0.5f;
        lp.retrigger = raw (idx[6]) > 0.5f;
        return lp;
    };
    lfoA.setParameters (lfoParams (lfo1Idx));
    lfoB.setParameters (lfoParams (lfo2Idx));
    env.setParameters ({ raw (envAttackIdx), raw (envReleaseIdx), raw (envGainIdx) });

    const auto seconds = static_cast<double> (numSamples) / sampleRate;
    std::array<float, numSourceSlots> src {};
    src[lfo1] = lfoA.advance (seconds, t.bpm, t.playing, t.ppq, t.hasPpq);
    src[lfo2] = lfoB.advance (seconds, t.bpm, t.playing, t.ppq, t.hasPpq);
    env.process (input, numChannels, numSamples);
    src[envelope] = env.getValue();
    src[macro1] = std::clamp (raw (macro1Idx), 0.0f, 1.0f);
    src[macro2] = std::clamp (raw (macro2Idx), 0.0f, 1.0f);
    for (size_t i = 0; i < src.size(); ++i)
        sourceValues[i].store (src[i], std::memory_order_relaxed);

    offsets.fill (0.0f);
    std::array<bool, modTargets.size()> touched {};
    for (int s = 0; s < numModSlots; ++s)
    {
        const auto i = static_cast<size_t> (s);
        const auto source = juce::roundToInt (raw (sourceIdx[i]));
        const auto target = juce::roundToInt (raw (targetIdx[i]));
        const auto amount = std::clamp (raw (amountIdx[i]), -1.0f, 1.0f);
        float applied = 0.0f;
        if (source > off && source < numSourceSlots && target > 0 && target < static_cast<int> (modTargets.size()) && std::abs (amount) > 0.0f)
        {
            applied = amount * src[static_cast<size_t> (source)];
            offsets[static_cast<size_t> (target)] += applied;
            touched[static_cast<size_t> (target)] = true;
        }
        slotOffsets[i].store (applied, std::memory_order_relaxed);
    }

    for (size_t tIdx = 1; tIdx < modTargets.size(); ++tIdx)
    {
        if (! touched[tIdx])
            continue;
        const auto& target = targets[tIdx];
        if (target.param == nullptr)
            continue;
        const auto base = raw (target.paramIndex);
        const auto norm = std::clamp (target.param->convertTo0to1 (base) + offsets[tIdx], 0.0f, 1.0f);
        p.setOverride (static_cast<size_t> (target.paramIndex), target.param->convertFrom0to1 (norm));
    }
}
} // namespace sfx
