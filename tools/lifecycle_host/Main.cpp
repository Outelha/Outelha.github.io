// SHOBEATS FX plugin lifecycle stress host.
//
// Loads the real built VST3 through JUCE's VST3 hosting (which unloads the module
// with ExitDll + FreeLibrary/dlclose once the last instance is gone) and runs host-like
// lifecycle sequences many times. Prints every step so a crash log shows exactly where
// it stopped. Exit code 0 = every scenario completed.
//
// This approximates what a DAW does when inserting/removing a plugin; it is not FL Studio.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#if JUCE_WINDOWS
 #include <windows.h>
#endif

#include <atomic>
#include <thread>
#include <vector>

namespace
{
using namespace juce;

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

void log (const String& s)
{
    std::fprintf (stdout, "%s\n", s.toRawUTF8());
    std::fflush (stdout);
}

void pump (int ms)
{
    MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

bool moduleLoaded()
{
#if JUCE_WINDOWS
    return GetModuleHandleW (L"ShobeatsFX.vst3") != nullptr;
#else
    return false;
#endif
}

struct Host
{
    AudioPluginFormatManager formats;
    PluginDescription description;

    explicit Host (const File& bundle)
    {
        OwnedArray<PluginDescription> found;
#if JUCE_PLUGINHOST_AU && JUCE_MAC
        // A .component path loads the Audio Unit. The AU must be installed (registered with
        // the system), e.g. in ~/Library/Audio/Plug-Ins/Components.
        if (bundle.hasFileExtension ("component"))
        {
            formats.addFormat (std::make_unique<AudioUnitPluginFormat>());
            AudioUnitPluginFormat au;
            au.findAllTypesForFile (found, bundle.getFullPathName());
        }
        else
#endif
        {
            formats.addFormat (std::make_unique<VST3PluginFormat>());
            VST3PluginFormat vst3;
            vst3.findAllTypesForFile (found, bundle.getFullPathName());
        }
        if (found.isEmpty())
        {
            log ("ERROR: no plugin found in " + bundle.getFullPathName());
            std::exit (2);
        }
        description = *found[0];
        log ("Plugin: " + description.name + " (" + description.fileOrIdentifier + ")");
    }

    std::unique_ptr<AudioPluginInstance> create()
    {
        String error;
        auto instance = formats.createPluginInstance (description, sampleRate, blockSize, error);
        if (instance == nullptr)
        {
            log ("ERROR: createPluginInstance failed: " + error);
            std::exit (3);
        }
        return instance;
    }
};

void prepare (AudioPluginInstance& p)
{
    p.setPlayConfigDetails (2, 2, sampleRate, blockSize);
    p.prepareToPlay (sampleRate, blockSize);
}

void process (AudioPluginInstance& p, int blocks, int seed = 1)
{
    AudioBuffer<float> buffer (2, blockSize);
    MidiBuffer midi;
    Random rng (seed);
    for (int b = 0; b < blocks; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                buffer.setSample (ch, i, (rng.nextFloat() * 2.0f - 1.0f) * 0.3f);
        p.processBlock (buffer, midi);
    }
}

// Switch on every pedal and load a few settings so all DSP and UI paths are active.
void enableEverything (AudioPluginInstance& p)
{
    for (auto* param : p.getParameters())
        if (param->getName (64).endsWithIgnoreCase (" On"))
            param->setValueNotifyingHost (1.0f);
}

// Real desktop windows by default. "--offscreen" keeps editors off the desktop (for
// headless X servers without a window manager); they still paint and run their timers.
bool useDesktopWindows = true;

struct EditorWindow final : public DocumentWindow
{
    explicit EditorWindow (AudioProcessorEditor* editor)
        : DocumentWindow ("SHOBEATS FX lifecycle", Colours::black, DocumentWindow::closeButton, useDesktopWindows)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (editor, true);
        if (useDesktopWindows)
            setVisible (true);
        else
            setBounds (0, 0, editor->getWidth(), editor->getHeight());
    }
};

// Opens the editor in a visible window, lets it paint and run its timers, then closes it.
void showEditor (AudioPluginInstance& p, int pumpMs, bool closeWithoutPumping = false)
{
    auto* editor = p.createEditorAndMakeActive();
    if (editor == nullptr)
        return;
    auto window = std::make_unique<EditorWindow> (editor);
    // Force at least one full paint even if the window manager delays exposure.
    { auto snapshot = editor->createComponentSnapshot (editor->getLocalBounds()); }
    pump (pumpMs);
    window.reset(); // deletes the editor (content owned)
    if (! closeWithoutPumping)
        pump (20);
}

void finishInstance (std::unique_ptr<AudioPluginInstance> p)
{
    p->releaseResources();
    p.reset();
}

AudioProcessorParameter* findParameter (AudioPluginInstance& p, const String& name)
{
    for (auto* param : p.getParameters())
        if (param->getName (64) == name)
            return param;
    return nullptr;
}

// Latency as the HOST sees it through the plugin format (VST3 restartComponent / AU latency
// property), checked against the delay really measured by cross-correlation. Every switch
// ending in " On" is off except Pitch (at 0 st, 100 % mix), so the output is a pure delay.
bool checkHostLatency (Host& host)
{
    bool ok = true;
    for (const double sr : { 44100.0, 48000.0, 88200.0, 96000.0 })
    {
        for (const bool pitchOn : { false, true })
        {
            auto p = host.create();
            p->setPlayConfigDetails (2, 2, sr, blockSize);
            p->prepareToPlay (sr, blockSize);
            for (auto* param : p->getParameters())
                if (param->getName (64).endsWithIgnoreCase (" On"))
                    param->setValueNotifyingHost (0.0f);
            if (auto* pitch = findParameter (*p, "Pitch On"))
                pitch->setValueNotifyingHost (pitchOn ? 1.0f : 0.0f);
            else
                { log ("ERROR: no 'Pitch On' parameter"); return false; }

            // Deliver the parameter changes (VST3 sends them with process calls), then let the
            // plugin's message-thread timer report the new latency to the host.
            AudioBuffer<float> silence (2, blockSize);
            MidiBuffer midi;
            for (int b = 0; b < 40; ++b) { silence.clear(); p->processBlock (silence, midi); }
            pump (300);
            for (int b = 0; b < 40; ++b) { silence.clear(); p->processBlock (silence, midi); }
            pump (100);
            const auto reported = p->getLatencySamples();

            const auto maxLag = static_cast<int> (sr * 0.03);
            const int n = maxLag + 16384;
            std::vector<float> in (static_cast<size_t> (n)), out (static_cast<size_t> (n));
            Random rng (5);
            float lp = 0.0f;
            for (auto& x : in)
                x = 0.4f * (lp += 0.25f * ((rng.nextFloat() * 2.0f - 1.0f) - lp));
            AudioBuffer<float> buffer (2, blockSize);
            for (int start = 0; start < n; start += blockSize)
            {
                buffer.clear();
                const auto len = std::min (blockSize, n - start);
                for (int i = 0; i < len; ++i)
                    for (int ch = 0; ch < 2; ++ch)
                        buffer.setSample (ch, i, in[static_cast<size_t> (start + i)]);
                p->processBlock (buffer, midi);
                for (int i = 0; i < len; ++i)
                    out[static_cast<size_t> (start + i)] = buffer.getSample (0, i);
            }
            int best = 0;
            double bestValue = -1.0;
            for (int lag = 0; lag <= maxLag; ++lag)
            {
                double acc = 0.0;
                for (int i = maxLag; i < n; ++i)
                    acc += static_cast<double> (in[static_cast<size_t> (i - lag)]) * out[static_cast<size_t> (i)];
                if (acc > bestValue) { bestValue = acc; best = lag; }
            }
            const bool match = best == reported;
            ok = ok && match;
            log ("  latency " + String (sr / 1000.0, 1) + " kHz pitch " + (pitchOn ? "on " : "off")
                 + ": host sees " + String (reported) + " samples, measured " + String (best)
                 + (match ? "  OK" : "  MISMATCH"));
            finishInstance (std::move (p));
            pump (5);
        }
    }
    return ok;
}

} // namespace

int main (int argc, char* argv[])
{
    if (argc < 2)
    {
        std::fprintf (stderr, "usage: %s <path to ShobeatsFX.vst3 or ShobeatsFX.component> [scale] [--offscreen]\n", argv[0]);
        return 1;
    }
    for (int a = 2; a < argc; ++a)
        if (String (argv[a]) == "--offscreen")
            useDesktopWindows = false;
    ScopedJuceInitialiser_GUI juceInit;
    const File bundle (String::fromUTF8 (argv[1]));
    const auto scale = argc > 2 ? jmax (1, String (argv[2]).getIntValue()) : 1;
    Host host (bundle);

    auto scenario = [] (const String& name) { log ("=== Scenario " + name); };
    auto progress = [] (const String& name, int i) {
        if (i % 10 == 0)
            log ("  " + name + " #" + String (i) + "  module loaded: " + String (moduleLoaded() ? "yes" : "no"));
    };

    scenario ("A: create / process / destroy, no editor");
    for (int i = 0; i < 100 * scale; ++i)
    {
        progress ("A", i);
        auto p = host.create();
        prepare (*p);
        enableEverything (*p);
        process (*p, 40, i);
        finishInstance (std::move (p));
        pump (5);
    }

    scenario ("B: create / process / editor shown / editor closed / destroy");
    for (int i = 0; i < 100 * scale; ++i)
    {
        progress ("B", i);
        auto p = host.create();
        prepare (*p);
        enableEverything (*p);
        process (*p, 20, i);
        showEditor (*p, 120);
        process (*p, 20, i + 1);
        finishInstance (std::move (p));
        pump (5);
    }

    scenario ("C: editor opened, closed and reopened, then destroy");
    for (int i = 0; i < 30 * scale; ++i)
    {
        progress ("C", i);
        auto p = host.create();
        prepare (*p);
        process (*p, 10, i);
        showEditor (*p, 80);
        showEditor (*p, 80);
        showEditor (*p, 40);
        finishInstance (std::move (p));
        pump (5);
    }

    scenario ("D: editor closed and instance destroyed immediately (no message processing in between)");
    for (int i = 0; i < 100 * scale; ++i)
    {
        progress ("D", i);
        auto p = host.create();
        prepare (*p);
        enableEverything (*p);
        process (*p, 10, i);
        showEditor (*p, 60, true);
        finishInstance (std::move (p));
    }
    pump (50);

    scenario ("E: rapid create / destroy");
    for (int i = 0; i < 200 * scale; ++i)
    {
        progress ("E", i);
        auto p = host.create();
        p.reset();
    }

    scenario ("F: several instances, editors open, removed in mixed order");
    for (int i = 0; i < 20 * scale; ++i)
    {
        progress ("F", i);
        std::vector<std::unique_ptr<AudioPluginInstance>> instances;
        for (int k = 0; k < 3; ++k)
        {
            instances.push_back (host.create());
            prepare (*instances.back());
            enableEverything (*instances.back());
            process (*instances.back(), 10, i + k);
        }
        std::vector<std::unique_ptr<EditorWindow>> windows;
        for (int k = 0; k < 2; ++k)
            if (auto* e = instances[static_cast<size_t> (k)]->createEditorAndMakeActive())
                windows.push_back (std::make_unique<EditorWindow> (e));
        pump (100);
        windows[1].reset();
        finishInstance (std::move (instances[1]));
        pump (20);
        windows[0].reset();
        finishInstance (std::move (instances[0]));
        finishInstance (std::move (instances[2]));
        pump (10);
    }

    scenario ("G: audio thread running while the editor opens and closes, then stop and destroy");
    for (int i = 0; i < 30 * scale; ++i)
    {
        progress ("G", i);
        auto p = host.create();
        prepare (*p);
        enableEverything (*p);
        std::atomic<bool> running { true };
        std::thread audio ([&] {
            int seed = 0;
            while (running.load())
                process (*p, 1, ++seed);
        });
        showEditor (*p, 150);
        showEditor (*p, 50, true);
        running = false;
        audio.join();
        finishInstance (std::move (p));
        pump (10);
    }

    scenario ("H: latency reported through the plugin format = measured delay (44.1 / 48 / 88.2 / 96 kHz, Pitch off and on)");
    if (! checkHostLatency (host))
    {
        log ("ERROR: host-visible latency does not match the measured delay");
        return 4;
    }

    log ("Module loaded after all scenarios: " + String (moduleLoaded() ? "yes" : "no"));
    log ("ALL LIFECYCLE SCENARIOS COMPLETED");
    return 0;
}
