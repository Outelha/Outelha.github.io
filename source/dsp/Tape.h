#pragma once

#include "DspCommon.h"

#include <array>

namespace sfx::dsp
{
// Tape machine emulation: asymmetric magnetic saturation, wow (slow pitch
// drift) and flutter (fast pitch wobble) via a modulated delay, hiss, and
// "age" degradation (high-frequency loss plus random level dropouts).
class Tape
{
public:
    static constexpr float maxDriveDb = 24.0f;
    static constexpr float maxWowMs = 3.0f;
    static constexpr float maxFlutterMs = 0.3f;

    struct Parameters
    {
        float driveDb = 6.0f;
        float wow = 0.3f;     // 0..1
        float flutter = 0.2f; // 0..1
        float noise = 0.0f;   // 0..1, hiss level up to about -30 dBFS
        float age = 0.2f;     // 0..1 degradation
        float mix = 1.0f;
        bool enabled = true;

        // Added in 0.8. Defaults reproduce the earlier sound exactly.
        float wowRateHz = 0.55f;     // centre rate of the wow sine
        float flutterRateHz = 6.5f;  // rate of the flutter sine
        float scrape = 0.0f;         // 0..1 fast, noisy pitch roughness (scrape flutter, ~60-110 Hz)
        float flux = 0.0f;           // 0..1 random variation of level and treble (uneven oxide / flux)
        float lowCutHz = 20.0f;      // playback-head low cut; 20 Hz = off
    };

    static constexpr float minWowRateHz = 0.01f, maxWowRateHz = 4.0f;
    static constexpr float minFlutterRateHz = 2.0f, maxFlutterRateHz = 20.0f;
    static constexpr float maxScrapeMs = 0.08f;
    static constexpr float minLowCutHz = 20.0f, maxLowCutHz = 500.0f;

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;
    void setParameters (const Parameters& p) noexcept;
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // Global Drift adds slow wow; Unstable adds flutter and level dropouts.
    void setMovement (Movement m) noexcept;

private:
    static constexpr int maxChannels = 2;
    static constexpr int coefficientInterval = 32;

    double sampleRate = 44100.0;
    bool firstUpdate = true;

    std::array<DelayLine, maxChannels> delays;
    std::array<DcBlocker, maxChannels> dc;
    std::array<Svf, maxChannels> headLoss;
    std::array<OnePoleLowpass, maxChannels> hissFilter;
    std::array<Noise, maxChannels> hiss { Noise { 0x1234567u }, Noise { 0x7654321u } };
    RandomDrift wowDrift, flutterDrift, dropout, fluxDrift;
    std::array<Svf, maxChannels> lowCut;
    std::array<OnePoleLowpass, maxChannels> fluxTone;
    Svf scrapeBand;
    Noise scrapeNoise { 0x5c7a9eu };
    bool lowCutOn = false;

    float wowPhase = 0.0f, flutterPhase = 0.0f;
    void updateBaseDelay() noexcept;

    float paramWow = 0.0f, paramFlutter = 0.0f;
    Movement movement;
    Smoother drive, comp, wow, flutter, noiseLevel, age, mix, drift, instability, baseDelay;
    Smoother wowRate, flutterRate, scrape, flux, lowCutHz;
    float paramScrape = 0.0f;
    float legacyReadLimit = 1.0f;
};
} // namespace sfx::dsp
