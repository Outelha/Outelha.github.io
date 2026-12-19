#pragma once

#include "ChainOrder.h"
#include "ModulationEngine.h"
#include "Parameters.h"
#include "VisualFeed.h"
#include "presets/PresetManager.h"
#include "dsp/Chorus.h"
#include "dsp/Delay.h"
#include "dsp/Resampler.h"
#include "dsp/Reverb.h"
#include "dsp/Reverse.h"
#include "dsp/Saturation.h"
#include "dsp/Tape.h"
#include "dsp/Tremolo.h"
#include "dsp/Utility.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>

namespace sfx
{
// Peak meters written by the audio thread, read (and cleared) by the UI.
struct LevelMeters
{
    std::array<std::atomic<float>, 2> input {}, output {};

    static void update (std::atomic<float>& slot, float peak) noexcept
    {
        auto prev = slot.load (std::memory_order_relaxed);
        while (peak > prev && ! slot.compare_exchange_weak (prev, peak, std::memory_order_relaxed)) {}
    }
    static float take (std::atomic<float>& slot) noexcept { return slot.exchange (0.0f, std::memory_order_relaxed); }
};

class ShobeatsAudioProcessor final : public juce::AudioProcessor,
                                     private juce::Timer
{
public:
    // Saturation runs at 4x to keep aliasing out of the audible band.
    static constexpr int oversamplingFactorLog2 = 2;
    static constexpr double defaultBpm = 120.0;

    ShobeatsAudioProcessor();
    ~ShobeatsAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    ChainOrder& getChainOrder() noexcept { return chainOrder; }
    LevelMeters& getMeters() noexcept { return meters; }
    const VisualFeed& getVisualFeed() const noexcept { return visualFeed; }
    const ModulationEngine& getModulation() const noexcept { return modulation; }
    const ParameterReader& getParameterReader() const noexcept { return params; }
    // Output stereo correlation (+1 mono .. -1 out of phase), updated every block.
    float getOutputCorrelation() const noexcept { return outputCorrelation.load (std::memory_order_relaxed); }
    double getCurrentBpm() const noexcept { return currentBpm.load (std::memory_order_relaxed); }
    // True when the tempo comes from the host's transport (not the 120 BPM fallback).
    bool isTempoFromHost() const noexcept { return tempoFromHost.load (std::memory_order_relaxed); }

    // For tests and hosts without a playhead.
    void setFallbackBpm (double bpm) noexcept { fallbackBpm = bpm; }

    PresetManager& getPresetManager() noexcept { return *presetManager; }

    // Requests a short fade-out -> (optional tail reset) -> fade-in on the audio thread.
    // Called before applying a preset so switching while audio plays is click- and spike-free.
    void requestTransition (bool resetTails) noexcept
    {
        if (resetTails)
            resetRequested.store (true);
        transitionRequested.store (true);
    }

    void setCurrentPresetLabel (const juce::String& name, const juce::String& category);
    std::pair<juce::String, juce::String> getCurrentPresetLabel() const;

    static constexpr double fadeOutSeconds = 0.008, fadeInSeconds = 0.04;

    // Latency (0.8): the 4x oversampler always adds a few samples; the Pitch module adds
    // PitchShifter::latencyFor() while it is switched on. The value reported to the host
    // follows the Pitch switch; it is updated on the message thread (never the audio thread).
    int getBaseLatencySamples() const noexcept { return baseLatency.load (std::memory_order_relaxed); }
    int getPitchLatencySamples() const noexcept { return pitchLatency.load (std::memory_order_relaxed); }
    // Latency that matches the current parameter values.
    int getExpectedLatencySamples() const noexcept;
    // Delay the audio thread currently applies (follows the Pitch switch after a short fade).
    int getProcessingLatencySamples() const noexcept { return processingLatency.load (std::memory_order_relaxed); }
    // Message thread: report the expected latency to the host if it changed. Called by a
    // timer, after loading a state and in prepareToPlay(); public for tests.
    void updateReportedLatency();

private:
    void updateDspParameters (double bpm) noexcept;
    void processChunk (juce::dsp::AudioBlock<float> block) noexcept;
    void processModulated (juce::dsp::AudioBlock<float> block, double bpm) noexcept;
    void processEffect (EffectId id, juce::dsp::AudioBlock<float>& block) noexcept;
    double readHostBpm() const;
    bool hostReportsTempo() const;

    juce::AudioProcessorValueTreeState state;
    ParameterReader params;
    ChainOrder chainOrder;

    dsp::Saturation saturation;
    dsp::Resampler resampler;
    dsp::Tape tape;
    dsp::Chorus chorus;
    dsp::Tremolo tremolo;
    dsp::Reverse reverse;
    dsp::Delay delay;
    dsp::Reverb reverb;
    dsp::PitchShifter pitch;
    dsp::Equalizer equalizer;
    dsp::StereoWidth stereoWidth;
    ModulationEngine modulation;
    ModulationEngine::Transport transport;
    std::atomic<float> outputCorrelation { 1.0f };

    // True once prepareToPlay() has allocated every DSP resource. Hosts may call process()
    // before that (FL Studio does: see juce_audio_plugin_client_VST3.cpp); until then
    // audio passes through untouched. Resources stay allocated after releaseResources().
    std::atomic<bool> prepared { false };

    void timerCallback() override { updateReportedLatency(); }
    std::atomic<int> baseLatency { 0 }, pitchLatency { 0 }, processingLatency { 0 }, reportedLatency { 0 };
    bool pitchEngaged = false; // audio thread: Pitch delay currently in the signal path
    bool pitchParameterOn() const noexcept;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    int maxChunkSize = 512;
    int preparedChannels = 0;
    double preparedSampleRate = 44100.0;

    juce::SmoothedValue<float> inputGain, outputGain, globalMix;

    // Dry path for the global mix, delayed to match the oversampling latency.
    std::array<dsp::DelayLine, 2> dryDelay;
    juce::AudioBuffer<float> dryBuffer;

    // Latency-matching delay used while the host bypasses the plugin.
    std::array<dsp::DelayLine, 2> bypassDelay;

    LevelMeters meters;
    VisualFeed visualFeed;

    // Click-free transitions (preset loads, chain reordering).
    enum class Fade
    {
        none,
        out,
        in
    };
    void resetEffects() noexcept;
    Fade fade = Fade::none;
    int fadeRemaining = 0, fadeOutLength = 1, fadeInLength = 1;
    std::atomic<bool> transitionRequested { false }, resetRequested { false };
    bool resetAtSwitch = false;
    ChainOrder::Order activeOrder = ChainOrder::defaultOrder();

    std::unique_ptr<PresetManager> presetManager;
    juce::SpinLock labelLock;
    juce::String presetName, presetCategory;

    std::atomic<double> currentBpm { defaultBpm };
    std::atomic<bool> tempoFromHost { false };
    double fallbackBpm = defaultBpm;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShobeatsAudioProcessor)
};
} // namespace sfx
