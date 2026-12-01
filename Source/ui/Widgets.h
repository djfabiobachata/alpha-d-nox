// Alpha D-NOX - custom widgets (VU meters, activity scope, LCDs, LED bar, terminal, knobs).
#pragma once

#include "DnoxLookAndFeel.h"

#include <functional>

namespace dnox::ui
{

/** Rotary knob with a name label and an LCD-style value read-out. */
class LabeledKnob final : public juce::Component
{
public:
    LabeledKnob (const juce::String& name, const juce::String& style, bool showValue = true);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
    std::function<juce::String (double)> formatter;

private:
    juce::String name;
    bool showValue;
};

/** Small glowing LCD with "ghost" segments behind the text. */
class Lcd final : public juce::Component
{
public:
    explicit Lcd (float fontHeight = 20.0f, juce::Justification j = juce::Justification::centred);
    void setText (const juce::String& t, const juce::String& ghost = {});
    void setTextColour (juce::Colour c) { if (c != colour) { colour = c; repaint(); } }
    void paint (juce::Graphics&) override;

private:
    juce::String text, ghostText;
    float fontH;
    juce::Justification just;
    juce::Colour colour = colours::cyan;
};

/** Analog VU meter (0 VU = -18 dBFS) with needle ballistics. */
class VuMeter final : public juce::Component
{
public:
    explicit VuMeter (const juce::String& label);
    void setLevel (float rmsLinear, float peakLinear);  // call from a timer (~30 Hz)
    void paint (juce::Graphics&) override;

private:
    void paintFace (juce::Graphics&);
    CachedLayer face;
    float drawnDb = -100.0f, drawnPeak = -1.0f;
    juce::String label;
    float needleDb = -40.0f;
    float peakHold = 0.0f;
    int peakTimer = 0;
};

/** Horizontal LED bar (used for the amount of noise being removed). */
class LedBar final : public juce::Component
{
public:
    LedBar (int segments, float maxValue, juce::String unit);
    void setValue (float v);
    void paint (juce::Graphics&) override;

private:
    int segments;
    float maxValue;
    juce::String unit;
    float value = 0.0f;
};

/** CRT style activity display: output (cyan) over removed noise (violet). */
class ActivityScope final : public juce::Component
{
public:
    ActivityScope() { setOpaque (true); }
    void setData (const float* out, const float* removed, int count); // oldest first
    void paint (juce::Graphics&) override;
    void setNoiseMode (bool b) { if (b != noiseMode) { noiseMode = b; repaint(); } }

private:
    CachedLayer back, overlay;
    std::vector<float> out, rem;
    bool noiseMode = false;
};

/** Green-screen style status terminal. */
class Terminal final : public juce::Component
{
public:
    void setLines (const juce::StringArray& l);
    void paint (juce::Graphics&) override;

private:
    juce::StringArray lines;
};

} // namespace dnox::ui
