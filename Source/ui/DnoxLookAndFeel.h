// Alpha D-NOX - look & feel: retro hardware, violet / cyan.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace dnox::ui
{

namespace colours
{
    const juce::Colour chassis     { 0xff16131d };
    const juce::Colour chassisHi   { 0xff221d2c };
    const juce::Colour topBar      { 0xff262130 };
    const juce::Colour panel       { 0xff4b1f70 };
    const juce::Colour panelHi     { 0xff5e2a8a };
    const juce::Colour panelLo     { 0xff34154f };
    const juce::Colour panelEdge   { 0xff8a4cc4 };
    const juce::Colour header      { 0xff250f39 };
    const juce::Colour cyan        { 0xff2ee8ff };
    const juce::Colour cyanDim     { 0xff127985 };
    const juce::Colour violet      { 0xffb455ff };
    const juce::Colour magenta     { 0xffff4fd8 };
    const juce::Colour text        { 0xffece4f7 };
    const juce::Colour textDim     { 0xffa999bf };
    const juce::Colour lcdBg       { 0xff061619 };
    const juce::Colour lcdGhost    { 0xff0c2a2f };
    const juce::Colour metalHi     { 0xffd9d8e0 };
    const juce::Colour metalLo     { 0xff5d5a68 };
}

/** Fonts embedded in the binary (OFL licensed). */
struct Fonts
{
    static juce::Font logo (float h);   // Black Ops One
    static juce::Font label (float h);  // Rajdhani Bold
    static juce::Font labelSemi (float h);
    static juce::Font mono (float h);   // Share Tech Mono
};

/** Slider component property "knob": "big" | "medium" | "small". */
class DnoxLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    DnoxLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    juce::Label* createSliderTextBox (juce::Slider&) override;

    static void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius, float angle);
    static void drawPanel (juce::Graphics&, juce::Rectangle<float> r, const juce::String& title);
    static void drawRecess (juce::Graphics&, juce::Rectangle<float> r, float corner);
    static void drawGlowText (juce::Graphics&, const juce::String&, juce::Rectangle<float>,
                              juce::Font, juce::Colour, juce::Justification, float glow = 0.35f);

private:
    void drawKnurledKnob (juce::Graphics&, juce::Rectangle<float> r, float angle, bool big);
};

} // namespace dnox::ui
