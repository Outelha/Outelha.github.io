#include "GlobalPanel.h"

#include <array>

#include "Hardware.h"
#include "PluginProcessor.h"
#include "dsp/Utility.h"

namespace sfx::ui
{
using namespace juce;

namespace
{
const Colour pitchAccent { 0xffb072ff };
const Colour eqAccent { 0xff35eadc };
const Colour widthAccent { 0xff4f8dff };
const Colour modAccent { 0xffff7a1f };

const Rectangle<int> infoArea { 52, 30, 262, 120 };
const Rectangle<int> tabArea { 50, 170, 266, 38 };
const Rectangle<int> backArea { 50, 330, 150, 38 };

void compactKnob (Knob& k)
{
    k.setValueWindow (true);
    k.setCaptionFont (font (Type::labelBold, 14.0f, 0.04f));
    k.getSlider().setTextBoxStyle (Slider::TextBoxBelow, false, 74, 22);
}

float raw (APVTS& s, const char* id) { return s.getRawParameterValue (id)->load (std::memory_order_relaxed); }
} // namespace

//==============================================================================
EqCurve::EqCurve (APVTS& s) : state (s)
{
    setInterceptsMouseClicks (false, false);
    startTimerHz (15);
}

void EqCurve::timerCallback()
{
    const std::array<float, 8> now { raw (state, ParamID::eqEnabled), raw (state, ParamID::eqLowFreq), raw (state, ParamID::eqLowGain),
                                     raw (state, ParamID::eqMidFreq), raw (state, ParamID::eqMidGain), raw (state, ParamID::eqMidQ),
                                     raw (state, ParamID::eqHighFreq), raw (state, ParamID::eqHighGain) };
    if (now != lastValues)
    {
        lastValues = now;
        repaint();
    }
}

void EqCurve::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    hw::drawRecess (g, b, 8.0f, Palette::display);
    const auto plot = b.reduced (10.0f, 8.0f);

    // Grid: 0 dB line, +-6 / +-12 dB, and 100 Hz / 1 kHz / 10 kHz.
    constexpr float range = 15.0f;
    auto yFor = [&] (float db) { return plot.getCentreY() - db / range * plot.getHeight() * 0.5f; };
    auto xFor = [&] (float hz) { return plot.getX() + plot.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); };
    g.setColour (Colours::white.withAlpha (0.06f));
    for (auto db : { -12.0f, -6.0f, 6.0f, 12.0f })
        g.drawHorizontalLine (roundToInt (yFor (db)), plot.getX(), plot.getRight());
    for (auto hz : { 100.0f, 1000.0f, 10000.0f })
        g.drawVerticalLine (roundToInt (xFor (hz)), plot.getY(), plot.getBottom());
    g.setColour (Colours::white.withAlpha (0.16f));
    g.drawHorizontalLine (roundToInt (yFor (0.0f)), plot.getX(), plot.getRight());
    g.setFont (font (Type::label, 11.0f, 0.1f));
    g.setColour (Palette::textFaint);
    for (auto [hz, text] : { std::pair { 100.0f, "100" }, { 1000.0f, "1k" }, { 10000.0f, "10k" } })
        g.drawText (text, Rectangle<float> (xFor (hz) + 3.0f, plot.getBottom() - 13.0f, 30.0f, 12.0f), Justification::centredLeft, false);

    dsp::Equalizer::Parameters p;
    p.enabled = true;
    p.lowHz = lastValues[1];
    p.lowGainDb = lastValues[2];
    p.midHz = lastValues[3];
    p.midGainDb = lastValues[4];
    p.midQ = lastValues[5];
    p.highHz = lastValues[6];
    p.highGainDb = lastValues[7];
    const bool on = lastValues[0] > 0.5f;

    Path curve;
    const int steps = jmax (32, roundToInt (plot.getWidth() / 2.0f));
    for (int i = 0; i <= steps; ++i)
    {
        const auto x = plot.getX() + plot.getWidth() * static_cast<float> (i) / static_cast<float> (steps);
        const auto hz = 20.0f * std::pow (1000.0f, (x - plot.getX()) / plot.getWidth());
        const auto db = on ? jlimit (-range, range, dsp::Equalizer::magnitudeDb (p, hz, 48000.0)) : 0.0f;
        i == 0 ? curve.startNewSubPath (x, yFor (db)) : curve.lineTo (x, yFor (db));
    }
    if (on)
    {
        Path fill (curve);
        fill.lineTo (plot.getRight(), yFor (0.0f));
        fill.lineTo (plot.getX(), yFor (0.0f));
        fill.closeSubPath();
        g.setColour (eqAccent.withAlpha (0.12f));
        g.fillPath (fill);
    }
    g.setColour (on ? eqAccent : Palette::textFaint);
    g.strokePath (curve, PathStrokeType (on ? 2.0f : 1.2f));
}

//==============================================================================
CorrelationMeter::CorrelationMeter (const ShobeatsAudioProcessor& p) : processor (p)
{
    setInterceptsMouseClicks (false, false);
    setTooltip ("Output stereo correlation: +1 = mono, 0 = wide, below 0 = phase problems in mono");
    startTimerHz (20);
}

void CorrelationMeter::timerCallback()
{
    const auto v = jlimit (-1.0f, 1.0f, processor.getOutputCorrelation());
    if (std::abs (v - shown) > 0.005f)
    {
        shown = v;
        repaint();
    }
}

void CorrelationMeter::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setFont (font (Type::label, 13.0f, 0.12f));
    g.setColour (Palette::textDim);
    g.drawText ("CORRELATION", b.removeFromTop (16.0f), Justification::centredLeft, false);
    auto labels = b.removeFromBottom (14.0f);
    const auto bar = b.reduced (0.0f, 3.0f);
    hw::drawRecess (g, bar, bar.getHeight() * 0.5f, Palette::display);
    const auto inner = bar.reduced (4.0f, 4.0f);
    const auto centre = inner.getCentreX();
    const auto x = centre + shown * inner.getWidth() * 0.5f;
    const auto colour = shown < 0.0f ? Palette::ledOn : (shown < 0.3f ? ledAmber : widthAccent);
    g.setColour (colour.withAlpha (0.75f));
    g.fillRoundedRectangle (Rectangle<float> (jmin (centre, x), inner.getY(), std::abs (x - centre), inner.getHeight()), 2.0f);
    g.setColour (Colours::white.withAlpha (0.25f));
    g.drawVerticalLine (roundToInt (centre), inner.getY(), inner.getBottom());
    g.setColour (Palette::textFaint);
    g.setFont (font (Type::label, 11.0f, 0.1f));
    g.drawText ("-1", labels, Justification::centredLeft, false);
    g.drawText ("0", labels, Justification::centred, false);
    g.drawText ("+1", labels, Justification::centredRight, false);
}

//==============================================================================
ModulationLight::ModulationLight (const ShobeatsAudioProcessor& p, int i, bool isSlot, Colour c)
    : processor (p), index (i), slot (isSlot), accent (c)
{
    setInterceptsMouseClicks (false, false);
    startTimerHz (30);
}

void ModulationLight::timerCallback()
{
    const auto& m = processor.getModulation();
    const auto v = slot ? m.getSlotOffset (index) : m.getSourceValue (index);
    if (std::abs (v - shown) > 0.004f)
    {
        shown = v;
        repaint();
    }
}

void ModulationLight::paint (Graphics& g)
{
    // Vertical bipolar bar: centre = 0, up = positive.
    const auto b = getLocalBounds().toFloat();
    hw::drawRecess (g, b, 4.0f, Palette::display);
    const auto inner = b.reduced (3.0f);
    const auto mid = inner.getCentreY();
    const auto y = mid - jlimit (-1.0f, 1.0f, shown) * inner.getHeight() * 0.5f;
    g.setColour (accent.withAlpha (0.8f));
    g.fillRect (Rectangle<float> (inner.getX(), jmin (mid, y), inner.getWidth(), jmax (1.0f, std::abs (y - mid))));
}

//==============================================================================
ChoiceBox::ChoiceBox (APVTS& state, const String& paramId)
{
    if (auto* choice = dynamic_cast<AudioParameterChoice*> (state.getParameter (paramId)))
        addItemList (choice->choices, 1);
    setColour (ComboBox::backgroundColourId, Palette::display);
    setColour (ComboBox::outlineColourId, Palette::panelEdge);
    setColour (ComboBox::textColourId, Palette::text);
    setColour (ComboBox::arrowColourId, Palette::textDim);
    if (auto* param = state.getParameter (paramId))
        setTooltip (param->getName (64));
    attachment = std::make_unique<APVTS::ComboBoxAttachment> (state, paramId, *this);
}

//==============================================================================
GlobalPanel::GlobalPanel (ShobeatsAudioProcessor& p) : processor (p), state (p.getState())
{
    addAndMakeVisible (backdrop);
    for (auto* b : { &back, &utilityTab, &modTab })
        addAndMakeVisible (*b);
    for (auto* b : { &utilityTab, &modTab })
    {
        b->setClickingTogglesState (false);
        b->setColour (TextButton::buttonOnColourId, brandOrange.withAlpha (0.35f));
    }
    back.setTooltip ("Back to the selected pedal's settings");
    back.onClick = [this] {
        if (onClose)
            onClose();
    };
    utilityTab.onClick = [this] { showPage (Page::utility); };
    modTab.onClick = [this] { showPage (Page::modulation); };
    build();
}

void GlobalPanel::showPage (Page newPage)
{
    page = newPage;
    build();
}

void GlobalPanel::build()
{
    knobs.clear();
    swaps.clear();
    chips.clear();
    boxes.clear();
    lights.clear();
    curve.reset();
    correlation.reset();
    sectionTitles.clear();
    utilityTab.setToggleState (page == Page::utility, dontSendNotification);
    modTab.setToggleState (page == Page::modulation, dontSendNotification);

    auto knob = [&] (const char* id, const char* caption, Colour accent, Rectangle<int> r) {
        auto* k = knobs.add (new Knob (state, id, caption, accent));
        compactKnob (*k);
        k->setBounds (r);
        addAndMakeVisible (k);
    };
    auto chip = [&] (const char* id, const char* text, Colour accent, Rectangle<int> r, bool led = false) {
        auto* c = chips.add (new ToggleChip (state, id, text, accent, led));
        c->setBounds (r);
        addAndMakeVisible (c);
    };
    auto box = [&] (const String& id, Rectangle<int> r) {
        auto* b = boxes.add (new ChoiceBox (state, id));
        b->setBounds (r);
        addAndMakeVisible (b);
    };
    auto light = [&] (int index, bool slot, Colour accent, Rectangle<int> r) {
        auto* l = lights.add (new ModulationLight (processor, index, slot, accent));
        l->setBounds (r);
        addAndMakeVisible (l);
    };
    auto title = [&] (Rectangle<int> r, const String& text) { sectionTitles.add ({ r, text }); };

    if (page == Page::utility)
    {
        // Pitch (before the chain).
        title ({ 340, 30, 220, 20 }, "PITCH  (BEFORE THE CHAIN)");
        chip (ParamID::pitchEnabled, "On", pitchAccent, { 340, 56, 90, 34 }, true);
        knob (ParamID::pitchSemitones, "Shift", pitchAccent, { 336, 100, 112, 136 });
        knob (ParamID::pitchFine, "Fine", pitchAccent, { 448, 100, 112, 136 });
        knob (ParamID::pitchMix, "Mix", pitchAccent, { 392, 240, 112, 136 });

        // EQ (after the chain), with its real response curve.
        title ({ 590, 30, 360, 20 }, "EQ  (AFTER THE CHAIN)");
        chip (ParamID::eqEnabled, "On", eqAccent, { 590, 56, 90, 34 }, true);
        curve = std::make_unique<EqCurve> (state);
        curve->setBounds (690, 52, 270, 92);
        addAndMakeVisible (*curve);
        const int kw = 92, kh = 116;
        knob (ParamID::eqLowFreq, "Low Hz", eqAccent, { 586, 148, kw, kh });
        knob (ParamID::eqLowGain, "Low", eqAccent, { 586 + kw, 148, kw, kh });
        knob (ParamID::eqMidFreq, "Mid Hz", eqAccent, { 586 + 2 * kw, 148, kw, kh });
        knob (ParamID::eqMidGain, "Mid", eqAccent, { 586 + 3 * kw, 148, kw, kh });
        knob (ParamID::eqMidQ, "Mid Q", eqAccent, { 586 + kw / 2, 266, kw, kh });
        knob (ParamID::eqHighFreq, "High Hz", eqAccent, { 586 + kw / 2 + kw, 266, kw, kh });
        knob (ParamID::eqHighGain, "High", eqAccent, { 586 + kw / 2 + 2 * kw, 266, kw, kh });

        // Stereo width (after the EQ) and the output correlation.
        title ({ 990, 30, 230, 20 }, "STEREO WIDTH");
        chip (ParamID::widthEnabled, "On", widthAccent, { 990, 56, 90, 34 }, true);
        knob (ParamID::widthAmount, "Width", widthAccent, { 986, 100, 112, 136 });
        knob (ParamID::widthMonoBass, "Mono Bass", widthAccent, { 1098, 100, 112, 136 });
        correlation = std::make_unique<CorrelationMeter> (processor);
        correlation->setBounds (996, 262, 210, 58);
        addAndMakeVisible (*correlation);
    }
    else
    {
        // Two LFOs.
        for (int l = 0; l < 2; ++l)
        {
            const int y = 30 + l * 180;
            const auto n = String (l + 1);
            title ({ 340, y, 290, 20 }, "LFO " + n);
            const auto* shape = l == 0 ? ParamID::lfo1Shape : ParamID::lfo2Shape;
            const auto* sync = l == 0 ? ParamID::lfo1Sync : ParamID::lfo2Sync;
            const auto* uni = l == 0 ? ParamID::lfo1Unipolar : ParamID::lfo2Unipolar;
            const auto* retrig = l == 0 ? ParamID::lfo1Retrigger : ParamID::lfo2Retrigger;
            box (shape, { 340, y + 24, 128, 30 });
            chip (sync, "Sync", modAccent, { 474, y + 24, 54, 30 });
            chip (uni, "Uni", modAccent, { 532, y + 24, 46, 30 });
            chip (retrig, "Retrig", modAccent, { 582, y + 24, 58, 30 });
            auto* s = swaps.add (new SyncSwap (state, sync, l == 0 ? ParamID::lfo1Rate : ParamID::lfo2Rate,
                                               l == 0 ? ParamID::lfo1Division : ParamID::lfo2Division, "Rate", modAccent, Knob::Style::panel));
            s->forEachKnob (compactKnob);
            s->setBounds (340, y + 58, 112, 116);
            addAndMakeVisible (s);
            knob (l == 0 ? ParamID::lfo1Phase : ParamID::lfo2Phase, "Phase", modAccent, { 456, y + 58, 112, 116 });
            light (l == 0 ? ModulationEngine::lfo1 : ModulationEngine::lfo2, false, modAccent, { 588, y + 66, 22, 96 });
        }

        // Envelope follower and macros.
        title ({ 660, 30, 200, 20 }, "ENVELOPE");
        knob (ParamID::envAttack, "Attack", modAccent, { 648, 54, 72, 116 });
        knob (ParamID::envRelease, "Release", modAccent, { 720, 54, 72, 116 });
        knob (ParamID::envGain, "Sens.", modAccent, { 792, 54, 72, 116 });
        light (ModulationEngine::envelope, false, modAccent, { 866, 62, 10, 96 });
        title ({ 660, 210, 200, 20 }, "MACROS");
        knob (ParamID::macro1, "Macro 1", modAccent, { 656, 238, 100, 136 });
        knob (ParamID::macro2, "Macro 2", modAccent, { 766, 238, 100, 136 });

        // The 8-slot matrix: source -> destination x amount, with the live offset.
        title ({ 890, 30, 330, 20 }, "MATRIX  (SOURCE  >  DESTINATION  x  AMOUNT)");
        for (int s = 0; s < numModSlots; ++s)
        {
            const int y = 56 + s * 41;
            box (modSourceId (s), { 890, y, 92, 32 });
            box (modTargetId (s), { 986, y, 132, 32 });
            auto* k = knobs.add (new Knob (state, modAmountId (s), {}, modAccent));
            k->hideCaption();
            k->getSlider().setSliderStyle (Slider::LinearBar);
            k->getSlider().setTextBoxStyle (Slider::TextBoxLeft, false, 72, 32); // LinearBar: value drawn over the bar
            k->getSlider().setColour (Slider::trackColourId, modAccent.withAlpha (0.45f));
            k->setBounds (1122, y, 72, 32);
            addAndMakeVisible (k);
            light (s, true, modAccent, { 1198, y + 2, 14, 28 });
        }
    }

    sendLookAndFeelChange();
    backdrop.repaint();
    resized();
}

void GlobalPanel::resized()
{
    backdrop.setBounds (getLocalBounds());
    auto tabs = tabArea;
    utilityTab.setBounds (tabs.removeFromTop (38));
    modTab.setBounds (tabArea.translated (0, 48));
    back.setBounds (backArea);
}

void GlobalPanel::paintPanel (Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (2.0f);
    hw::drawBezelPanel (g, b, 22.0f, 9.0f, true);
    for (auto x : { 0.36f, 0.62f, 0.86f })
        hw::drawLightSeam (g, { b.getX() + b.getWidth() * x, b.getY() + 5.0f }, b.getWidth() * 0.16f, brandOrange, 0.9f);

    auto info = infoArea.toFloat();
    hw::drawEngraved (g, "GLOBAL", info.removeFromTop (18.0f), font (Type::label, 15.0f, 0.18f), Justification::centredLeft, Colour (0xffbdb3a4));
    const auto heading = page == Page::utility ? String ("UTILITY") : String ("MODULATION");
    const auto titleArea = info.removeFromTop (44.0f);
    g.setFont (font (Type::title, 44.0f, 0.02f));
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawText (heading, titleArea.translated (0.0f, 2.0f), Justification::centredLeft, false);
    g.setGradientFill (ColourGradient (brandOrange.brighter (0.5f), 0.0f, titleArea.getY() + 6.0f, brandOrange.darker (0.1f), 0.0f, titleArea.getBottom() - 4.0f, false));
    g.drawText (heading, titleArea, Justification::centredLeft, false);
    g.setColour (Colour (0xffe2dcd2));
    g.setFont (font (Type::bodyItalic, 15.0f));
    g.drawFittedText (page == Page::utility ? "Pitch runs before the pedal chain; EQ and Width shape the result after it."
                                            : "LFOs, envelope and macros move up to 8 destinations without changing the saved values.",
                      info.toNearestInt(), Justification::topLeft, 3, 0.9f);

    // Section dividers and titles.
    g.setColour (Colours::white.withAlpha (0.07f));
    const std::array<float, 2> dividers = page == Page::utility ? std::array<float, 2> { 574.0f, 976.0f }
                                                                : std::array<float, 2> { 644.0f, 880.0f };
    for (auto x : dividers)
        g.fillRect (x, 34.0f, 1.0f, 340.0f);
    g.fillRect (330.0f, 34.0f, 1.0f, 340.0f);
    for (const auto& [r, text] : sectionTitles)
        hw::drawEngraved (g, text, r.toFloat(), font (Type::label, 13.5f, 0.16f), Justification::centredLeft, Colour (0xffc8c0b2));
}
} // namespace sfx::ui
