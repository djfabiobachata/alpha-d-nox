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
        if (args.size() > 2)
            proc->setCurrentProgram (args[2].getIntValue());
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
};

START_JUCE_APPLICATION (SnapshotApp)
