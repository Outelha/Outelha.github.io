#pragma once

#include "Controls.h"

namespace sfx
{
class ShobeatsAudioProcessor;
}

namespace sfx::ui
{
// Response curve of the 3-band EQ, drawn from the same filter design the DSP uses
// (dsp::Equalizer::magnitudeDb), so what is shown is what is heard.
class EqCurve final : public juce::Component, private juce::Timer
{
public:
    explicit EqCurve (APVTS& state);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    APVTS& state;
    std::array<float, 8> lastValues {};
};

// Output stereo correlation (+1 mono .. -1 out of phase) on a horizontal scale.
class CorrelationMeter final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit CorrelationMeter (const ShobeatsAudioProcessor&);
    void paint (juce::Graphics&) override;
    float getShownValue() const noexcept { return shown; }

private:
    void timerCallback() override;
    const ShobeatsAudioProcessor& processor;
    float shown = 1.0f;
};

// Live value of a modulation source (LFO 1/2, envelope, macros) or slot offset.
class ModulationLight final : public juce::Component, private juce::Timer
{
public:
    // slot < 0: show source `index`; otherwise show the offset of slot `index`.
    ModulationLight (const ShobeatsAudioProcessor&, int index, bool slot, juce::Colour accent);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    const ShobeatsAudioProcessor& processor;
    int index;
    bool slot;
    juce::Colour accent;
    float shown = 0.0f;
};

// Combo box bound to a choice parameter.
class ChoiceBox final : public juce::ComboBox
{
public:
    ChoiceBox (APVTS& state, const juce::String& paramId);

private:
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

// GLOBAL page of the Advanced view: the utility modules that sit outside the pedal chain
// (Pitch before it; EQ and Width after it) and the modulation section (LFOs, envelope
// follower, macros and the 8-slot matrix). Uses the same controls and hardware styling as
// the pedal settings panel.
class GlobalPanel final : public juce::Component
{
public:
    enum class Page
    {
        utility,
        modulation
    };

    explicit GlobalPanel (ShobeatsAudioProcessor&);
    void resized() override;
    void showPage (Page);
    Page getPage() const noexcept { return page; }

    std::function<void()> onClose;

    // For tests: every control bound to a parameter on the current page.
    int getNumBoundControls() const noexcept { return knobs.size() + chips.size() + boxes.size(); }

private:
    void paintPanel (juce::Graphics&);
    void build();

    ShobeatsAudioProcessor& processor;
    APVTS& state;
    Page page = Page::utility;
    Backdrop backdrop { [this] (juce::Graphics& g) { paintPanel (g); } };
    juce::TextButton back { "<  Pedals" }, utilityTab { "Pitch / EQ / Width" }, modTab { "Modulation" };
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<SyncSwap> swaps;
    juce::OwnedArray<ToggleChip> chips;
    juce::OwnedArray<ChoiceBox> boxes;
    juce::OwnedArray<ModulationLight> lights;
    std::unique_ptr<EqCurve> curve;
    std::unique_ptr<CorrelationMeter> correlation;
    juce::Array<std::pair<juce::Rectangle<int>, juce::String>> sectionTitles;
};
} // namespace sfx::ui
