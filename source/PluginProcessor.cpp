#include "PluginProcessor.h"

#include "PluginEditor.h"

namespace sfx
{
namespace
{
constexpr auto stateTag = "ShobeatsFXState";
constexpr auto chainOrderProperty = "chainOrder";
constexpr auto presetNameProperty = "presetName";
constexpr auto presetCategoryProperty = "presetCategory";

float blockPeak (const juce::dsp::AudioBlock<float>& block, size_t channel) noexcept
{
    const auto* data = block.getChannelPointer (channel);
    float peak = 0.0f;
    for (size_t i = 0; i < block.getNumSamples(); ++i)
        peak = std::max (peak, std::abs (data[i]));
    return peak;
}

// Parameter lookup with the index resolved once per call site (thread-safe static).
#define SFX_INDEX(id) ([] { static const int index = ::sfx::ParameterReader::indexOf (id); return index; }())

std::array<float*, 2> pointersOf (juce::dsp::AudioBlock<float>& block) noexcept
{
    std::array<float*, 2> p {};
    for (size_t ch = 0; ch < std::min<size_t> (2, block.getNumChannels()); ++ch)
        p[ch] = block.getChannelPointer (ch);
    return p;
}
} // namespace

ShobeatsAudioProcessor::ShobeatsAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, stateTag, createParameterLayout()),
      params (state),
      modulation (state)
{
    presetManager = std::make_unique<PresetManager> (*this);
    startTimer (50);
}

ShobeatsAudioProcessor::~ShobeatsAudioProcessor()
{
    stopTimer();
}

bool ShobeatsAudioProcessor::pitchParameterOn() const noexcept
{
    // The stored value (never modulated), safe to read on the message thread.
    return params.getRaw (static_cast<size_t> (SFX_INDEX (ParamID::pitchEnabled))) > 0.5f;
}

int ShobeatsAudioProcessor::getExpectedLatencySamples() const noexcept
{
    return getBaseLatencySamples() + (pitchParameterOn() ? getPitchLatencySamples() : 0);
}

void ShobeatsAudioProcessor::updateReportedLatency()
{
    if (! prepared.load (std::memory_order_acquire))
        return;
    const auto expected = getExpectedLatencySamples();
    reportedLatency.store (expected, std::memory_order_relaxed);
    if (getLatencySamples() != expected)
        setLatencySamples (expected);
}

void ShobeatsAudioProcessor::setCurrentPresetLabel (const juce::String& name, const juce::String& category)
{
    const juce::SpinLock::ScopedLockType lock (labelLock);
    presetName = name;
    presetCategory = category;
}

std::pair<juce::String, juce::String> ShobeatsAudioProcessor::getCurrentPresetLabel() const
{
    const juce::SpinLock::ScopedLockType lock (labelLock);
    return { presetName, presetCategory };
}

bool ShobeatsAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void ShobeatsAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedChannels = std::max (1, std::min (2, getTotalNumOutputChannels()));
    preparedSampleRate = sampleRate;
    maxChunkSize = std::max (1, samplesPerBlock);

    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
        static_cast<size_t> (preparedChannels), static_cast<size_t> (oversamplingFactorLog2),
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    oversampling->initProcessing (static_cast<size_t> (maxChunkSize));

    const auto base = static_cast<int> (std::lround (oversampling->getLatencyInSamples()));
    const auto pitchDelay = dsp::PitchShifter::latencyFor (sampleRate);
    baseLatency.store (base, std::memory_order_relaxed);
    pitchLatency.store (pitchDelay, std::memory_order_relaxed);
    pitchEngaged = pitchParameterOn();
    const auto latency = base + (pitchEngaged ? pitchDelay : 0);
    processingLatency.store (latency, std::memory_order_relaxed);
    reportedLatency.store (latency, std::memory_order_relaxed);
    setLatencySamples (latency);
    const auto maxLatency = static_cast<size_t> (base + pitchDelay);

    const auto osRate = sampleRate * static_cast<double> (oversampling->getOversamplingFactor());
    saturation.prepare (osRate, preparedChannels);
    resampler.prepare (sampleRate, preparedChannels);
    tape.prepare (sampleRate, preparedChannels);
    chorus.prepare (sampleRate, preparedChannels);
    tremolo.prepare (sampleRate, preparedChannels);
    reverse.prepare (sampleRate, preparedChannels);
    delay.prepare (sampleRate, preparedChannels);
    reverb.prepare (sampleRate, preparedChannels);
    pitch.prepare (sampleRate, preparedChannels);
    equalizer.prepare (sampleRate, preparedChannels);
    stereoWidth.prepare (sampleRate, preparedChannels);
    modulation.prepare (sampleRate);

    for (auto* g : { &inputGain, &outputGain, &globalMix })
        g->reset (sampleRate, 0.02);
    inputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (params.get (ParamID::inputGain)));
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (params.get (ParamID::outputGain)));
    globalMix.setCurrentAndTargetValue (params.get (ParamID::globalMix));

    dryBuffer.setSize (2, maxChunkSize, false, true, false);
    for (auto& d : dryDelay)
        d.prepare (maxLatency + 1);
    for (auto& d : bypassDelay)
        d.prepare (maxLatency + 1);

    fadeOutLength = std::max (1, static_cast<int> (sampleRate * fadeOutSeconds));
    fadeInLength = std::max (1, static_cast<int> (sampleRate * fadeInSeconds));
    fade = Fade::none;
    activeOrder = chainOrder.get();
    transitionRequested = false;
    resetRequested = false;

    visualFeed.prepare (sampleRate);
    updateDspParameters (fallbackBpm);
    reset();
    prepared.store (true, std::memory_order_release);
}

void ShobeatsAudioProcessor::releaseResources()
{
    if (oversampling)
        oversampling->reset();
}

void ShobeatsAudioProcessor::reset()
{
    resetEffects();
    pitch.reset();
    for (auto& d : dryDelay)
        d.reset();
    for (auto& d : bypassDelay)
        d.reset();
}

void ShobeatsAudioProcessor::resetEffects() noexcept
{
    if (oversampling)
        oversampling->reset();
    saturation.reset();
    resampler.reset();
    tape.reset();
    chorus.reset();
    tremolo.reset();
    reverse.reset();
    delay.reset();
    reverb.reset();
    pitch.restart(); // its input history is not a tail: keeping it avoids a 23 ms gap
    equalizer.reset();
    stereoWidth.reset();
    modulation.reset();
    // The dry path is cleared as in 0.7, except while Pitch delays it (same reason as above).
    if (! pitchEngaged)
        for (auto& d : dryDelay)
            d.reset();
}

double ShobeatsAudioProcessor::getTailLengthSeconds() const
{
    // Longest reverb plus a long feedback delay tail.
    return static_cast<double> (dsp::Reverb::maxDecaySeconds + dsp::Reverb::maxPredelayMs * 0.001f) + 10.0;
}

bool ShobeatsAudioProcessor::hostReportsTempo() const
{
    if (auto* head = getPlayHead())
        if (auto position = head->getPosition())
            return position->getBpm().hasValue();
    return false;
}

double ShobeatsAudioProcessor::readHostBpm() const
{
    if (auto* head = getPlayHead())
        if (auto position = head->getPosition())
            if (auto bpm = position->getBpm())
                if (*bpm > 0.0)
                    return *bpm;
    return fallbackBpm;
}

void ShobeatsAudioProcessor::updateDspParameters (double bpm) noexcept
{
    const auto& params_ = params;
    struct Reader
    {
        const ParameterReader& r;
        float get (int i) const noexcept { return r.getAt (i); }
        bool on (int i) const noexcept { return r.getAt (i) > 0.5f; }
        int choice (int i) const noexcept { return juce::roundToInt (r.getAt (i)); }
    } p { params_ };

    const dsp::Movement movement { p.get (SFX_INDEX (ParamID::drift)), p.get (SFX_INDEX (ParamID::unstable)) };
    saturation.setMovement (movement);
    resampler.setMovement (movement);
    tape.setMovement (movement);
    chorus.setMovement (movement);
    tremolo.setMovement (movement);
    reverse.setMovement (movement);
    delay.setMovement (movement);
    reverb.setMovement (movement);

    dsp::Saturation::Parameters sp;
    sp.enabled = p.on (SFX_INDEX (ParamID::satEnabled));
    sp.driveDb = p.get (SFX_INDEX (ParamID::satDrive));
    sp.tone = p.get (SFX_INDEX (ParamID::satTone));
    sp.mode = static_cast<dsp::Saturation::Mode> (std::clamp (p.choice (SFX_INDEX (ParamID::satMode)), 0, dsp::Saturation::numModes - 1));
    sp.outputDb = p.get (SFX_INDEX (ParamID::satOutput));
    sp.mix = p.get (SFX_INDEX (ParamID::satMix));
    sp.focusHz = p.get (SFX_INDEX (ParamID::satFreq));
    sp.focus = p.get (SFX_INDEX (ParamID::satFocus));
    sp.focusBandwidth = p.get (SFX_INDEX (ParamID::satBandwidth));
    saturation.setParameters (sp);

    dsp::Resampler::Parameters rp;
    rp.enabled = p.on (SFX_INDEX (ParamID::rsEnabled));
    rp.rateHz = p.get (SFX_INDEX (ParamID::rsRate));
    rp.bits = p.get (SFX_INDEX (ParamID::rsBits));
    rp.filterHz = p.get (SFX_INDEX (ParamID::rsFilter));
    rp.jitter = p.get (SFX_INDEX (ParamID::rsJitter));
    rp.mix = p.get (SFX_INDEX (ParamID::rsMix));
    rp.driveDb = p.get (SFX_INDEX (ParamID::rsDrive));
    rp.preFilter = p.on (SFX_INDEX (ParamID::rsPreFilter));
    resampler.setParameters (rp);

    dsp::Tape::Parameters tp;
    tp.enabled = p.on (SFX_INDEX (ParamID::tapeEnabled));
    tp.driveDb = p.get (SFX_INDEX (ParamID::tapeDrive));
    tp.wow = p.get (SFX_INDEX (ParamID::tapeWow));
    tp.flutter = p.get (SFX_INDEX (ParamID::tapeFlutter));
    tp.noise = p.get (SFX_INDEX (ParamID::tapeNoise));
    tp.age = p.get (SFX_INDEX (ParamID::tapeAge));
    tp.mix = p.get (SFX_INDEX (ParamID::tapeMix));
    tp.wowRateHz = p.get (SFX_INDEX (ParamID::tapeWowRate));
    tp.flutterRateHz = p.get (SFX_INDEX (ParamID::tapeFlutterRate));
    tp.scrape = p.get (SFX_INDEX (ParamID::tapeScrape));
    tp.flux = p.get (SFX_INDEX (ParamID::tapeFlux));
    tp.lowCutHz = p.get (SFX_INDEX (ParamID::tapeLowCut));
    tape.setParameters (tp);

    dsp::Chorus::Parameters cp;
    cp.enabled = p.on (SFX_INDEX (ParamID::chorusEnabled));
    cp.rateHz = p.get (SFX_INDEX (ParamID::chorusRate));
    cp.depth = p.get (SFX_INDEX (ParamID::chorusDepth));
    cp.delayMs = p.get (SFX_INDEX (ParamID::chorusDelay));
    cp.feedback = p.get (SFX_INDEX (ParamID::chorusFeedback));
    cp.width = p.get (SFX_INDEX (ParamID::chorusWidth));
    cp.mix = p.get (SFX_INDEX (ParamID::chorusMix));
    cp.waveform = static_cast<dsp::Chorus::Waveform> (std::clamp (p.choice (SFX_INDEX (ParamID::chorusWave)), 0, dsp::Chorus::numWaveforms - 1));
    cp.drive = p.get (SFX_INDEX (ParamID::chorusDrive));
    chorus.setParameters (cp);

    dsp::Tremolo::Parameters trp;
    trp.enabled = p.on (SFX_INDEX (ParamID::tremEnabled));
    trp.rateHz = p.get (SFX_INDEX (ParamID::tremRate));
    trp.sync = p.on (SFX_INDEX (ParamID::tremSync));
    trp.division = p.choice (SFX_INDEX (ParamID::tremDivision));
    trp.depth = p.get (SFX_INDEX (ParamID::tremDepth));
    trp.shape = static_cast<dsp::Tremolo::Shape> (std::clamp (p.choice (SFX_INDEX (ParamID::tremShape)), 0, dsp::Tremolo::numShapes - 1));
    trp.stereo = p.get (SFX_INDEX (ParamID::tremStereo));
    tremolo.setParameters (trp, bpm);

    dsp::Reverse::Parameters rvp;
    rvp.enabled = p.on (SFX_INDEX (ParamID::revEnabled));
    rvp.timeMs = p.get (SFX_INDEX (ParamID::revTime));
    rvp.sync = p.on (SFX_INDEX (ParamID::revSync));
    rvp.division = p.choice (SFX_INDEX (ParamID::revDivision));
    rvp.pitchSemitones = p.get (SFX_INDEX (ParamID::revPitch));
    rvp.mix = p.get (SFX_INDEX (ParamID::revMix));
    rvp.feedback = p.get (SFX_INDEX (ParamID::revFeedback));
    rvp.lowCutHz = p.get (SFX_INDEX (ParamID::revLowCut));
    rvp.highCutHz = p.get (SFX_INDEX (ParamID::revHighCut));
    reverse.setParameters (rvp, bpm);

    dsp::Delay::Parameters dp;
    dp.enabled = p.on (SFX_INDEX (ParamID::delayEnabled));
    dp.timeMs = p.get (SFX_INDEX (ParamID::delayTime));
    dp.sync = p.on (SFX_INDEX (ParamID::delaySync));
    dp.division = p.choice (SFX_INDEX (ParamID::delayDivision));
    dp.feedback = p.get (SFX_INDEX (ParamID::delayFeedback));
    dp.lowCutHz = p.get (SFX_INDEX (ParamID::delayLowCut));
    dp.highCutHz = p.get (SFX_INDEX (ParamID::delayHighCut));
    dp.pingPong = p.on (SFX_INDEX (ParamID::delayPingPong));
    dp.width = p.get (SFX_INDEX (ParamID::delayWidth));
    dp.mix = p.get (SFX_INDEX (ParamID::delayMix));
    dp.mode = static_cast<dsp::Delay::Mode> (std::clamp (p.choice (SFX_INDEX (ParamID::delayMode)), 0, dsp::Delay::numModes - 1));
    dp.drive = p.get (SFX_INDEX (ParamID::delayDrive));
    dp.modDepth = p.get (SFX_INDEX (ParamID::delayMod));
    dp.modRateHz = p.get (SFX_INDEX (ParamID::delayModRate));
    dp.freeze = p.on (SFX_INDEX (ParamID::delayFreeze));
    delay.setParameters (dp, bpm);

    dsp::Reverb::Parameters rbp;
    rbp.enabled = p.on (SFX_INDEX (ParamID::reverbEnabled));
    rbp.size = p.get (SFX_INDEX (ParamID::reverbSize));
    rbp.decaySeconds = p.get (SFX_INDEX (ParamID::reverbDecay));
    rbp.damping = p.get (SFX_INDEX (ParamID::reverbDamping));
    rbp.predelayMs = p.get (SFX_INDEX (ParamID::reverbPredelay));
    rbp.width = p.get (SFX_INDEX (ParamID::reverbWidth));
    rbp.mix = p.get (SFX_INDEX (ParamID::reverbMix));
    rbp.mode = static_cast<dsp::Reverb::Mode> (std::clamp (p.choice (SFX_INDEX (ParamID::reverbMode)), 0, dsp::Reverb::numModes - 1));
    rbp.lowDamping = p.get (SFX_INDEX (ParamID::reverbLowDamp));
    rbp.modulation = p.get (SFX_INDEX (ParamID::reverbMod));
    reverb.setParameters (rbp);

    dsp::PitchShifter::Parameters pp;
    pp.enabled = pitchEngaged; // follows the parameter at the next silent switch (processChunk)
    pp.semitones = p.get (SFX_INDEX (ParamID::pitchSemitones));
    pp.fineCents = p.get (SFX_INDEX (ParamID::pitchFine));
    pp.mix = p.get (SFX_INDEX (ParamID::pitchMix));
    pitch.setParameters (pp);

    dsp::Equalizer::Parameters ep;
    ep.enabled = p.on (SFX_INDEX (ParamID::eqEnabled));
    ep.lowHz = p.get (SFX_INDEX (ParamID::eqLowFreq));
    ep.lowGainDb = p.get (SFX_INDEX (ParamID::eqLowGain));
    ep.midHz = p.get (SFX_INDEX (ParamID::eqMidFreq));
    ep.midGainDb = p.get (SFX_INDEX (ParamID::eqMidGain));
    ep.midQ = p.get (SFX_INDEX (ParamID::eqMidQ));
    ep.highHz = p.get (SFX_INDEX (ParamID::eqHighFreq));
    ep.highGainDb = p.get (SFX_INDEX (ParamID::eqHighGain));
    equalizer.setParameters (ep);

    dsp::StereoWidth::Parameters wp;
    wp.enabled = p.on (SFX_INDEX (ParamID::widthEnabled));
    wp.width = p.get (SFX_INDEX (ParamID::widthAmount));
    wp.monoBassHz = p.get (SFX_INDEX (ParamID::widthMonoBass));
    stereoWidth.setParameters (wp);

    inputGain.setTargetValue (juce::Decibels::decibelsToGain (p.get (SFX_INDEX (ParamID::inputGain))));
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (p.get (SFX_INDEX (ParamID::outputGain))));
    globalMix.setTargetValue (p.get (SFX_INDEX (ParamID::globalMix)));
}

void ShobeatsAudioProcessor::processEffect (EffectId id, juce::dsp::AudioBlock<float>& block) noexcept
{
    const auto numChannels = static_cast<int> (block.getNumChannels());
    const auto numSamples = static_cast<int> (block.getNumSamples());
    auto ptrs = pointersOf (block);

    switch (id)
    {
        case EffectId::saturation:
        {
            auto up = oversampling->processSamplesUp (block);
            auto upPtrs = pointersOf (up);
            saturation.process (upPtrs.data(), static_cast<int> (up.getNumChannels()), static_cast<int> (up.getNumSamples()));
            oversampling->processSamplesDown (block);
            break;
        }
        case EffectId::resampler: resampler.process (ptrs.data(), numChannels, numSamples); break;
        case EffectId::tape: tape.process (ptrs.data(), numChannels, numSamples); break;
        case EffectId::chorus: chorus.process (ptrs.data(), numChannels, numSamples); break;
        case EffectId::tremolo: tremolo.process (ptrs.data(), numChannels, numSamples); break;
        case EffectId::reverse: reverse.process (ptrs.data(), numChannels, numSamples); break;
        case EffectId::delay: delay.process (ptrs.data(), numChannels, numSamples); break;
        case EffectId::reverb: reverb.process (ptrs.data(), numChannels, numSamples); break;
    }
}

void ShobeatsAudioProcessor::processChunk (juce::dsp::AudioBlock<float> block) noexcept
{
    const auto numChannels = static_cast<int> (block.getNumChannels());
    const auto numSamples = static_cast<int> (block.getNumSamples());

    // Input gain + input meter.
    for (int i = 0; i < numSamples; ++i)
    {
        const auto g = inputGain.getNextValue();
        for (int ch = 0; ch < numChannels; ++ch)
            block.getChannelPointer (static_cast<size_t> (ch))[i] *= g;
    }
    for (size_t ch = 0; ch < block.getNumChannels(); ++ch)
        LevelMeters::update (meters.input[ch], blockPeak (block, ch));

    // Dry copy for the global mix, aligned with the delay the wet path has now.
    const auto latency = static_cast<size_t> (processingLatency.load (std::memory_order_relaxed));
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& line = dryDelay[static_cast<size_t> (ch)];
        const auto* in = block.getChannelPointer (static_cast<size_t> (ch));
        auto* dry = dryBuffer.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
        {
            line.push (in[i]);
            dry[i] = line.readInteger (latency);
        }
    }

    // Start a transition when a preset load was requested or the chain order changed:
    // the old sound fades out, the switch happens in silence, the new sound fades in.
    if (fade != Fade::out)
    {
        const bool requested = transitionRequested.exchange (false);
        // Switching Pitch on or off changes the delay of the whole signal, so it is done in
        // silence too: without the fade the timing would jump (a click or a doubled note).
        if (requested || chainOrder.get() != activeOrder || pitchParameterOn() != pitchEngaged)
        {
            resetAtSwitch = resetAtSwitch || resetRequested.exchange (false);
            fade = Fade::out;
            fadeRemaining = fadeOutLength;
        }
    }

    // Global pitch (0.8) ahead of the chain, so every pedal processes the shifted signal.
    {
        auto ptrs = pointersOf (block);
        pitch.process (ptrs.data(), numChannels, numSamples);
    }

    // The effect chain, in the active order. Saturation always runs through the
    // oversampler (even when off) so the reported latency never changes.
    for (auto id : activeOrder)
        processEffect (static_cast<EffectId> (id), block);

    // Global EQ and stereo width (0.8) after the chain.
    {
        auto ptrs = pointersOf (block);
        equalizer.process (ptrs.data(), numChannels, numSamples);
        stereoWidth.process (ptrs.data(), numChannels, numSamples);
    }

    // Global mix, output gain and the transition fade.
    for (int i = 0; i < numSamples; ++i)
    {
        const auto m = globalMix.getNextValue();
        auto g = outputGain.getNextValue();
        if (fade == Fade::out)
        {
            g *= static_cast<float> (fadeRemaining) / static_cast<float> (fadeOutLength);
            fadeRemaining = std::max (0, fadeRemaining - 1);
        }
        else if (fade == Fade::in)
        {
            g *= 1.0f - static_cast<float> (fadeRemaining) / static_cast<float> (fadeInLength);
            if (--fadeRemaining <= 0)
                fade = Fade::none;
        }
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* wet = block.getChannelPointer (static_cast<size_t> (ch));
            const auto dry = dryBuffer.getSample (ch, i);
            wet[i] = (dry + m * (wet[i] - dry)) * g;
        }
    }
    for (size_t ch = 0; ch < block.getNumChannels(); ++ch)
        LevelMeters::update (meters.output[ch], blockPeak (block, ch));
    if (numChannels > 1)
    {
        // Smoothed correlation for the width meter (about 300 ms).
        const auto c = dsp::StereoAnalysis::correlation (block.getChannelPointer (0), block.getChannelPointer (1), numSamples);
        const auto prev = outputCorrelation.load (std::memory_order_relaxed);
        const auto k = std::min (1.0f, static_cast<float> (numSamples) / static_cast<float> (preparedSampleRate * 0.3 + 1.0));
        outputCorrelation.store (prev + k * (c - prev), std::memory_order_relaxed);
    }
    {
        std::array<const float*, 2> out { block.getChannelPointer (0), block.getChannelPointer (numChannels > 1 ? 1u : 0u) };
        visualFeed.push (out.data(), std::min (numChannels, 2), numSamples);
    }

    // Silent now: switch to the new order, clear old tails, start fading in.
    if (fade == Fade::out && fadeRemaining == 0)
    {
        activeOrder = chainOrder.get();
        if (pitchParameterOn() != pitchEngaged)
        {
            pitchEngaged = ! pitchEngaged;
            dsp::PitchShifter::Parameters pp;
            pp.enabled = pitchEngaged;
            pp.semitones = params.getAt (SFX_INDEX (ParamID::pitchSemitones));
            pp.fineCents = params.getAt (SFX_INDEX (ParamID::pitchFine));
            pp.mix = params.getAt (SFX_INDEX (ParamID::pitchMix));
            pitch.setParameters (pp);
            processingLatency.store (getBaseLatencySamples() + (pitchEngaged ? getPitchLatencySamples() : 0), std::memory_order_relaxed);
        }
        if (resetAtSwitch)
        {
            resetEffects();
            resetAtSwitch = false;
        }
        fade = Fade::in;
        fadeRemaining = fadeInLength;
    }
}

void ShobeatsAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    // Not prepared yet: no DSP state exists, so pass the audio through unchanged.
    if (! prepared.load (std::memory_order_acquire))
        return;

    const auto bpm = readHostBpm();
    currentBpm.store (bpm, std::memory_order_relaxed);
    tempoFromHost.store (hostReportsTempo(), std::memory_order_relaxed);

    transport = {};
    transport.bpm = bpm;
    if (auto* head = getPlayHead())
        if (auto position = head->getPosition())
        {
            transport.playing = position->getIsPlaying();
            if (auto ppq = position->getPpqPosition())
            {
                transport.hasPpq = true;
                transport.ppq = *ppq;
            }
        }

    const auto channels = std::min (buffer.getNumChannels(), preparedChannels);
    juce::dsp::AudioBlock<float> full (buffer.getArrayOfWritePointers(), static_cast<size_t> (channels), static_cast<size_t> (buffer.getNumSamples()));

    if (modulation.isActive (params))
    {
        processModulated (full, bpm);
        return;
    }

    params.clearOverrides();
    updateDspParameters (bpm);

    // Hosts may exceed the announced block size; process in prepared-size chunks.
    for (size_t start = 0; start < full.getNumSamples(); start += static_cast<size_t> (maxChunkSize))
    {
        const auto len = std::min (static_cast<size_t> (maxChunkSize), full.getNumSamples() - start);
        processChunk (full.getSubBlock (start, len));
    }
}

void ShobeatsAudioProcessor::processModulated (juce::dsp::AudioBlock<float> full, double bpm) noexcept
{
    // Control-rate modulation: sources and destinations are updated every
    // ModulationEngine::controlInterval samples; each effect's own smoothing removes the steps.
    const auto step = static_cast<size_t> (std::min (maxChunkSize, ModulationEngine::controlInterval));
    const auto samplesToBeats = bpm / 60.0 / preparedSampleRate;
    for (size_t start = 0; start < full.getNumSamples(); start += step)
    {
        const auto len = std::min (step, full.getNumSamples() - start);
        auto sub = full.getSubBlock (start, len);
        std::array<const float*, 2> in { sub.getChannelPointer (0), sub.getChannelPointer (sub.getNumChannels() > 1 ? 1u : 0u) };

        auto t = transport;
        t.ppq += static_cast<double> (start) * samplesToBeats;
        params.clearOverrides();
        modulation.process (params, in.data(), static_cast<int> (std::min<size_t> (2, sub.getNumChannels())), static_cast<int> (len), t);
        updateDspParameters (bpm);
        processChunk (sub);
    }
    params.clearOverrides();
}

void ShobeatsAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    if (! prepared.load (std::memory_order_acquire))
        return; // the latency-compensation delay is not allocated yet; dry audio passes through

    // Delay the dry signal by the reported latency so bypassing does not shift timing.
    const auto latency = static_cast<size_t> (reportedLatency.load (std::memory_order_relaxed));
    const auto channels = std::min (buffer.getNumChannels(), 2);
    for (int ch = 0; ch < channels; ++ch)
    {
        auto& line = bypassDelay[static_cast<size_t> (ch)];
        auto* data = buffer.getWritePointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            line.push (data[i]);
            data[i] = line.readInteger (latency);
        }
    }
}

juce::AudioProcessorEditor* ShobeatsAudioProcessor::createEditor()
{
    return new ShobeatsAudioProcessorEditor (*this);
}

void ShobeatsAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto copy = state.copyState();
    copy.setProperty ("pluginVersion", JucePlugin_VersionString, nullptr);
    copy.setProperty (chainOrderProperty, chainOrder.toString(), nullptr);
    const auto [name, category] = getCurrentPresetLabel();
    copy.setProperty (presetNameProperty, name, nullptr);
    copy.setProperty (presetCategoryProperty, category, nullptr);
    if (auto xml = copy.createXml())
        copyXmlToBinary (*xml, destData);
}

void ShobeatsAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);
    requestTransition (true);
    if (! chainOrder.fromString (tree.getProperty (chainOrderProperty).toString()))
        chainOrder.set (ChainOrder::defaultOrder());
    state.replaceState (tree);
    presetManager->setCurrentLabel (tree.getProperty (presetNameProperty).toString(),
                                    tree.getProperty (presetCategoryProperty).toString());
    // Hosts read the latency right after restoring a project: report the Pitch delay now.
    if (juce::MessageManager::existsAndIsCurrentThread())
        updateReportedLatency();
}
} // namespace sfx

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new sfx::ShobeatsAudioProcessor();
}
