// Alpha D-NOX - editor.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "ui/DnoxLookAndFeel.h"
#include "ui/Widgets.h"
#include "ui/FileBar.h"

class AlphaDnoxEditor final : public juce::AudioProcessorEditor,
                              public juce::FileDragAndDropTarget,
                              private juce::Timer
{
public:
    static constexpr int kBaseWidth = 1000;
    static constexpr int kBaseHeight = 640;       // plugin
    static constexpr int kAppBarHeight = 76;      // extra file bar in the stand-alone app

    explicit AlphaDnoxEditor (AlphaDnoxProcessor&);
    ~AlphaDnoxEditor() override;

    void paint (juce::Graphics&) override {}
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    /** Everything is laid out at 1000x640 inside this component, then scaled. */
    class Content final : public juce::Component
    {
    public:
        Content();
        void paint (juce::Graphics&) override;
        bool musicMode = false;

    private:
        void paintBackground (juce::Graphics&);
        juce::Image noise;
        dnox::ui::CachedLayer background;
    };

    void timerCallback() override;
    void layout();
    void setChoice (const char* id, int index);
    void showPresetMenu();
    void stepPreset (int delta);
    void mouseDown (const juce::MouseEvent&) override;

    AlphaDnoxProcessor& proc;
    dnox::ui::DnoxLookAndFeel lnf;
    Content content;

    // top bar
    dnox::ui::Lcd presetLcd { 19.0f, juce::Justification::centredLeft };
    juce::TextButton prevBtn, nextBtn;
    dnox::ui::LabeledKnob outKnob { "OUTPUT", "small", false };
    juce::TextButton bypassBtn;

    // neural core
    dnox::ui::LabeledKnob dnoxKnob { {}, "big", false };
    dnox::ui::Lcd dnoxLcd { 21.0f };
    juce::TextButton voiceBtn { "VOICE" }, musicBtn { "MUSIC" };
    juce::TextButton naturalBtn { "NATURAL" }, focusBtn { "FOCUS" };
    juce::TextButton hissBtn { "HISS" }, clickBtn { "CLICK" }, humBtn { "HUM" };
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> toggleAttachments;

    // levels
    dnox::ui::VuMeter vuIn { "INPUT" }, vuOut { "OUTPUT" };
    dnox::ui::LedBar reductionBar { 16, 30.0f, "dB" };

    // scope
    dnox::ui::ActivityScope scope;
    juce::TextButton listenOutBtn { "OUTPUT" }, listenNoiseBtn { "NOISE" };

    // multiband
    juce::TextButton broadBtn { "BROADBAND" }, multiBtn { "MULTIBAND" };
    std::unique_ptr<dnox::ui::LabeledKnob> bandKnobs[5];
    std::unique_ptr<dnox::ui::LabeledKnob> xoverKnobs[4];

    dnox::ui::Terminal terminal;
    std::unique_ptr<dnox::ui::FileBar> fileBar;
    int baseHeight = kBaseHeight;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;
    std::unique_ptr<ButtonAttachment> bypassAttachment;

    float reductionSmoothed = 0.0f;
    int blink = 0;
    std::unique_ptr<juce::TooltipWindow> tooltips;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AlphaDnoxEditor)
};
