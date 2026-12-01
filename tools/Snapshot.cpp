// Developer tool: renders the Alpha D-NOX editor (with live meters) to a PNG.
// Build with -DDNOX_BUILD_SNAPSHOT=ON, run: dnox_snapshot out.png [scale] [preset]
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <random>

class SnapshotApp final : public juce::JUCEApplication, private juce::Timer
{
public:
    const juce::String getApplicationName() override { return "dnox_snapshot"; }
    const juce::String getApplicationVersion() override { return "1.0"; }

    void initialise (const juce::String& cmd) override
    {
        args = juce::StringArray::fromTokens (cmd, true);
        args.removeEmptyStrings();
        proc = std::make_unique<AlphaDnoxProcessor>();
        if (args.contains ("--app") || args.contains ("--export"))
            proc->enableAppSession();
        if (args.size() > 2 && args[2].containsOnly ("0123456789"))
            proc->setCurrentProgram (args[2].getIntValue());

        // headless export test: dnox_snapshot --export <in> <out> [voice|music]
        if (args[0] == "--export")
        {
            exportMode = true;
            if (args.size() > 3 && args[3] == "music")
                if (auto* prm = proc->apvts.getParameter ("source")) prm->setValueNotifyingHost (1.0f);
            proc->prepareToPlay (48000.0, 512);
            auto* s = proc->getSession();
            const juce::File in (args[1]), out (args[2]);
            s->open (in, [this, s, out] (bool ok, juce::String msg) {
                std::printf ("open: %d %s\n", (int) ok, msg.toRawUTF8());
                if (! ok) { setApplicationReturnValue (2); quit(); return; }
                std::printf ("length %.2f s video=%d\n", s->getLengthSeconds(), (int) s->isVideo());
                s->startExport (out, proc->makeEngineParams(),
                                [p = proc.get()] (int ch) { return p->createOfflineNeuralSet (ch); },
                                [this] (bool ok2, juce::String m2) {
                                    std::printf ("export: %d %s\n", (int) ok2, m2.toRawUTF8());
                                    setApplicationReturnValue (ok2 ? 0 : 3);
                                    quit();
                                });
            });
            return;
        }
        proc->prepareToPlay (44100.0, 512);
        buffer.setSize (2, 512);
        editor.reset (proc->createEditor());
        window = std::make_unique<juce::DocumentWindow> ("snap", juce::Colours::black, 0);
        window->setContentNonOwned (editor.get(), true);
        window->setVisible (true);
        startTimer (20);
    }

    void timerCallback() override
    {
        if (exportMode) return;
        // speech-like bursts + broadband noise
        for (int b = 0; b < 2; ++b)
        {
            for (int i = 0; i < 512; ++i)
            {
                const double t = (double) n++ / 44100.0;
                const double env = std::max (0.0, std::sin (2 * 3.14159 * 1.7 * t)) * (0.6 + 0.4 * std::sin (2 * 3.14159 * 4.3 * t));
                const double voice = env * 0.25 * (std::sin (2 * 3.14159 * 180 * t) + 0.5 * std::sin (2 * 3.14159 * 360 * t + 0.4)
                                                  + 0.3 * std::sin (2 * 3.14159 * 1250 * t));
                const float noise = 0.02f * nd (rng);
                for (int ch = 0; ch < 2; ++ch)
                    buffer.setSample (ch, i, (float) voice + noise);
            }
            juce::MidiBuffer mb;
            proc->processBlock (buffer, mb);
        }
        if (ticks == 149 && args.contains ("--paintbench"))
        {
            auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 30; ++i)
                editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
            auto t1 = juce::Time::getMillisecondCounterHiRes();
            std::printf ("full editor paint @2x: %.1f ms per frame\n", (t1 - t0) / 30.0);
            // typical meter tick: the two VU meters + scope + LED bar areas
            const juce::Rectangle<int> areas[] = { { 408, 124, 226, 214 }, { 668, 124, 306, 214 }, { 408, 362, 226, 34 } };
            auto t2 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 30; ++i)
                for (auto& a : areas)
                    editor->createComponentSnapshot (a, true, 2.0f);
            auto t3 = juce::Time::getMillisecondCounterHiRes();
            std::printf ("meter tick repaint @2x: %.2f ms per frame\n", (t3 - t2) / 30.0);
        }
        if (++ticks == 150)
        {
            const float scale = args.size() > 1 ? (float) args[1].getDoubleValue() : 1.0f;
            auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
            juce::File out (args.size() > 0 ? args[0] : "snapshot.png");
            out.deleteFile();
            juce::FileOutputStream os (out);
            juce::PNGImageFormat().writeImageToStream (img, os);
            os.flush();
            quit();
        }
    }

    void shutdown() override
    {
        stopTimer();
        if (window) window->clearContentComponent();
        window = nullptr;
        editor = nullptr;
        proc = nullptr;
    }

private:
    juce::StringArray args;
    std::unique_ptr<AlphaDnoxProcessor> proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    std::unique_ptr<juce::DocumentWindow> window;
    juce::AudioBuffer<float> buffer;
    std::mt19937 rng { 1 };
    std::normal_distribution<float> nd { 0.0f, 1.0f };
    int64_t n = 0;
    int ticks = 0;
    bool exportMode = false;
};

START_JUCE_APPLICATION (SnapshotApp)
