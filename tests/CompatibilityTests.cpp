// Backward compatibility (0.7 sessions and presets), modulation matrix behaviour in the real
// processor and the 0.8 importer mappings. The 0.7 state fixtures in fixtures/state_0_7 were
// written by the 0.7.0 build (commit 32a63c5) with tools/compat_render.
#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

using sfx::ShobeatsAudioProcessor;
namespace ParamID = sfx::ParamID;

namespace
{
struct Fixture
{
    juce::ScopedJuceInitialiser_GUI juce;
};

juce::File fixtureDir() { return juce::File (SFX_TEST_FIXTURE_DIR).getChildFile ("state_0_7"); }

void prepare (ShobeatsAudioProcessor& p, double sr = 48000.0, int block = 512)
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

std::vector<float> render (ShobeatsAudioProcessor& p, int blocks, int block = 512)
{
    std::vector<float> out;
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    int n = 0;
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < block; ++i, ++n)
        {
            const auto t = static_cast<float> (n) / 48000.0f;
            const auto s = 0.25f * std::sin (juce::MathConstants<float>::twoPi * 220.0f * t) + (n % 6000 == 0 ? 0.5f : 0.0f);
            buffer.setSample (0, i, s);
            buffer.setSample (1, i, 0.7f * s);
        }
        p.processBlock (buffer, midi);
        for (int i = 0; i < block; ++i)
        {
            out.push_back (buffer.getSample (0, i));
            out.push_back (buffer.getSample (1, i));
        }
    }
    return out;
}

bool allFinite (const std::vector<float>& v)
{
    return std::all_of (v.begin(), v.end(), [] (float x) { return std::isfinite (x); });
}
} // namespace

TEST_CASE_METHOD (Fixture, "Compatibility: 0.7 sessions load with every legacy value intact and new parameters at their defaults", "[compat]")
{
    const auto files = fixtureDir().findChildFiles (juce::File::findFiles, false, "*.state");
    REQUIRE (files.size() >= 5);

    for (const auto& file : files)
    {
        INFO (file.getFileName());
        juce::MemoryBlock data;
        REQUIRE (file.loadFileAsData (data));

        // What the 0.7 build stored.
        auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), static_cast<int> (data.getSize()));
        REQUIRE (xml != nullptr);
        std::map<juce::String, float> stored;
        for (auto* param : xml->getChildWithTagNameIterator ("PARAM"))
            stored[param->getStringAttribute ("id")] = static_cast<float> (param->getDoubleAttribute ("value"));
        REQUIRE (stored.size() == sfx::numLegacyParameters);

        ShobeatsAudioProcessor p;
        // Start from non-default new values: loading the old session must reset them.
        setParam (p, ParamID::delayDrive, 0.8f);
        setParam (p, ParamID::eqEnabled, 1.0f);
        setParam (p, sfx::modSourceId (0), 1.0f);
        p.setStateInformation (data.getData(), static_cast<int> (data.getSize()));

        for (std::size_t i = 0; i < sfx::numParameters; ++i)
        {
            const auto* id = sfx::allParameterIds[i];
            auto* param = p.getState().getParameter (id);
            REQUIRE (param != nullptr);
            const auto actual = param->convertFrom0to1 (param->getValue());
            if (i < sfx::numLegacyParameters)
            {
                REQUIRE (stored.count (id) == 1);
                CHECK (std::abs (actual - stored[id]) <= 1.0e-4f * std::max (1.0f, std::abs (stored[id])));
            }
            else
            {
                INFO (id);
                CHECK (param->getValue() == param->getDefaultValue());
            }
        }
        CHECK_FALSE (p.getModulation().isActive (p.getParameterReader()));
    }
}

TEST_CASE_METHOD (Fixture, "Compatibility: a reloaded 0.7 session renders exactly like the original processor", "[compat]")
{
    for (const auto& file : fixtureDir().findChildFiles (juce::File::findFiles, false, "*.state"))
    {
        INFO (file.getFileName());
        juce::MemoryBlock data;
        REQUIRE (file.loadFileAsData (data));

        ShobeatsAudioProcessor a;
        a.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
        juce::MemoryBlock resaved;
        a.getStateInformation (resaved);

        ShobeatsAudioProcessor b;
        b.setStateInformation (resaved.getData(), static_cast<int> (resaved.getSize()));
        prepare (a);
        prepare (b);
        a.setFallbackBpm (120.0);
        b.setFallbackBpm (120.0);
        const auto ra = render (a, 100), rb = render (b, 100);
        REQUIRE (allFinite (ra));
        CHECK (ra == rb);
    }
}

TEST_CASE_METHOD (Fixture, "Modulation: an LFO slot moves the sound but never the stored parameter", "[compat][modulation]")
{
    auto build = [] (bool modulated) {
        auto p = std::make_unique<ShobeatsAudioProcessor>();
        setParam (*p, ParamID::delayEnabled, 1.0f);
        setParam (*p, ParamID::delayMix, 0.5f);
        if (modulated)
        {
            setParam (*p, ParamID::lfo1Rate, 4.0f);
            setParam (*p, sfx::modSourceId (0), 1.0f); // LFO 1
            setParam (*p, sfx::modTargetId (0), 25.0f); // Delay Mix
            setParam (*p, sfx::modAmountId (0), 0.8f);
        }
        prepare (*p);
        p->setFallbackBpm (120.0);
        return p;
    };
    REQUIRE (juce::String (sfx::modTargets[25].paramId) == ParamID::delayMix);

    auto plain = build (false), moving = build (true);
    CHECK (moving->getModulation().isActive (moving->getParameterReader()));
    const auto a = render (*plain, 200), b = render (*moving, 200);
    REQUIRE (allFinite (b));
    double diff = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i)
        diff = std::max (diff, static_cast<double> (std::abs (a[i] - b[i])));
    CHECK (diff > 1.0e-3);

    auto* mix = moving->getState().getParameter (ParamID::delayMix);
    CHECK (std::abs (mix->convertFrom0to1 (mix->getValue()) - 0.5f) < 1.0e-4f);
}

TEST_CASE_METHOD (Fixture, "Modulation: every source on every slot at full depth stays finite at odd block sizes", "[compat][modulation]")
{
    ShobeatsAudioProcessor p;
    for (auto* id : { ParamID::satEnabled, ParamID::delayEnabled, ParamID::reverbEnabled, ParamID::chorusEnabled, ParamID::revEnabled,
                      ParamID::tapeEnabled, ParamID::rsEnabled, ParamID::tremEnabled, ParamID::eqEnabled, ParamID::widthEnabled, ParamID::pitchEnabled })
        setParam (p, id, 1.0f);
    setParam (p, ParamID::lfo1Shape, 6.0f);
    setParam (p, ParamID::lfo2Shape, 2.0f);
    setParam (p, ParamID::lfo2Rate, 20.0f);
    setParam (p, ParamID::envGain, 24.0f);
    setParam (p, ParamID::macro1, 1.0f);
    setParam (p, ParamID::macro2, 0.3f);
    for (int s = 0; s < sfx::numModSlots; ++s)
    {
        setParam (p, sfx::modSourceId (s), static_cast<float> (1 + s % sfx::numModSources));
        setParam (p, sfx::modTargetId (s), static_cast<float> (1 + (s * 5) % (static_cast<int> (sfx::modTargets.size()) - 1)));
        setParam (p, sfx::modAmountId (s), s % 2 == 0 ? 1.0f : -1.0f);
    }
    for (int block : { 1, 7, 31, 32, 33, 480, 4096 })
    {
        INFO ("block " << block);
        prepare (p, 48000.0, block);
        const auto out = render (p, std::max (4, 48000 / block / 2), block);
        CHECK (allFinite (out));
        float peak = 0.0f;
        for (auto x : out)
            peak = std::max (peak, std::abs (x));
        CHECK (peak < 16.0f);
    }
}

TEST_CASE_METHOD (Fixture, "Modulation: target list is append-only and every entry is a real, continuous parameter", "[compat][modulation]")
{
    ShobeatsAudioProcessor p;
    // The first 37 entries shipped with the 0.8 modulation design; their order is frozen.
    CHECK (juce::String (sfx::modTargets[1].paramId) == "satDrive");
    CHECK (juce::String (sfx::modTargets[36].paramId) == "globalMix");
    for (std::size_t t = 1; t < sfx::modTargets.size(); ++t)
    {
        INFO (sfx::modTargets[t].paramId);
        auto* param = dynamic_cast<juce::AudioParameterFloat*> (p.getState().getParameter (sfx::modTargets[t].paramId));
        CHECK (param != nullptr);
    }
}

//==============================================================================
// Importer: 0.8 mappings. The fixture is written for this test in the source file format.
TEST_CASE_METHOD (Fixture, "Import 0.8: reverse feedback/filters, delay drive, EQ, width and the LFO matrix are mapped", "[compat][import]")
{
    const char* xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<SonixAudio product="TONEFLX" version="1.5.1">
  <Core0>
    <FXGraph><Module id="ReverseDelay"/><Module id="Delay"/></FXGraph>
    <Parameters>
      <PARAM id="Core0_ReverseDelay_Active" value="1.0"/>
      <PARAM id="Core0_ReverseDelay_Feedback" value="0.5"/>
      <PARAM id="Core0_ReverseDelay_HPF" value="300.0"/>
      <PARAM id="Core0_ReverseDelay_LPF" value="4000.0"/>
      <PARAM id="Core0_Delay_Active" value="1.0"/>
      <PARAM id="Core0_Delay_Saturation" value="18.0"/>
      <PARAM id="Core0_Delay_ModDepth" value="0.2"/>
      <PARAM id="Core0_EQ_Active" value="1.0"/>
      <PARAM id="Core0_EQ_LowGain" value="-6.0"/>
      <PARAM id="Core0_EQ_LowFrequency" value="200.0"/>
      <PARAM id="Core0_Width_Width" value="1.5"/>
      <PARAM id="Core0_MOD1_Active" value="1.0"/>
      <PARAM id="Core0_MOD1_Shape" value="1.0"/>
      <PARAM id="Core0_MOD1_Sync" value="1.0"/>
      <PARAM id="Core0_MOD1_NoteDivision" value="4.0"/>
      <PARAM id="Core0_ModMatrix_MOD1_Core0_Delay_Mix" value="-0.4"/>
      <PARAM id="Core0_ModMatrix_MOD1_Core0_ReverseDelay_Mix" value="0.3"/>
    </Parameters>
  </Core0>
</SonixAudio>)";
    const auto r = sfx::PresetImporter::convert (xml, "Presets/test.fwd");
    REQUIRE (r.status == sfx::PresetImporter::Status::converted);
    const auto& p = r.preset.params;
    auto num = [&] (const char* id) { return static_cast<double> (p[id]); };

    CHECK (std::abs (num (ParamID::revFeedback) - 0.5) < 1.0e-6);
    CHECK (std::abs (num (ParamID::revLowCut) - 300.0) < 1.0e-6);
    CHECK (std::abs (num (ParamID::revHighCut) - 4000.0) < 1.0e-6);
    CHECK (std::abs (num (ParamID::delayDrive) - 1.0) < 1.0e-6);
    CHECK (std::abs (num (ParamID::delayMod) - 0.2) < 1.0e-6);
    CHECK (static_cast<bool> (p[ParamID::eqEnabled]));
    CHECK (std::abs (num (ParamID::eqLowGain) + 6.0) < 1.0e-6);
    CHECK (std::abs (num (ParamID::widthAmount) - 1.5) < 1.0e-6);

    CHECK (p[ParamID::lfo1Shape].toString() == "Triangle");
    CHECK (p[ParamID::lfo1Division].toString() == "1/4");
    CHECK (p[sfx::modSourceId (0)].toString() == "LFO 1");
    CHECK (p[sfx::modTargetId (0)].toString() == "Delay Mix");
    CHECK (std::abs (num (sfx::modAmountId (0)) + 0.4) < 1.0e-6);
    CHECK (p[sfx::modTargetId (1)].toString() == "Rev Mix");

    // The converted preset loads into the processor and the matrix is live.
    ShobeatsAudioProcessor proc;
    r.preset.applyTo (proc.getState(), proc.getChainOrder());
    auto* target = proc.getState().getParameter (sfx::modTargetId (0));
    CHECK (target->getCurrentValueAsText() == "Delay Mix");
    CHECK (proc.getModulation().isActive (proc.getParameterReader()));
}
