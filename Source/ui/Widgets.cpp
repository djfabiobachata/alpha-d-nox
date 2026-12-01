// Alpha D-NOX - custom widgets implementation.
#include "Widgets.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace dnox::ui
{
using namespace juce;

//==============================================================================
LabeledKnob::LabeledKnob (const String& n, const String& style, bool value)
    : name (n), showValue (value)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    slider.getProperties().set ("knob", style);
    slider.setMouseDragSensitivity (style == "big" ? 320 : 220);
    slider.setVelocityBasedMode (false);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
}

void LabeledKnob::resized()
{
    auto r = getLocalBounds();
    if (name.isNotEmpty())
        r.removeFromTop (18);
    if (showValue)
        r.removeFromBottom (22);
    slider.setBounds (r);
}

void LabeledKnob::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (name.isNotEmpty())
        DnoxLookAndFeel::drawGlowText (g, name, r.removeFromTop (18.0f), Fonts::label (15.0f), colours::text,
                                       Justification::centred, 0.0f);
    if (showValue)
    {
        auto vr = r.removeFromBottom (20.0f).withSizeKeepingCentre (jmin (r.getWidth(), 70.0f), 19.0f);
        DnoxLookAndFeel::drawRecess (g, vr, 3.0f);
        const auto txt = formatter ? formatter (slider.getValue()) : slider.getTextFromValue (slider.getValue());
        DnoxLookAndFeel::drawGlowText (g, txt, vr, Fonts::mono (14.0f),
                                       isEnabled() ? colours::cyan : colours::cyanDim, Justification::centred, 0.5f);
    }
}

//==============================================================================
Lcd::Lcd (float h, Justification j) : fontH (h), just (j) {}

void Lcd::setText (const String& t, const String& ghost)
{
    if (t == text && ghost == ghostText)
        return;
    text = t;
    ghostText = ghost;
    repaint();
}

void Lcd::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    DnoxLookAndFeel::drawRecess (g, r, 4.0f);
    auto tr = r.reduced (8.0f, 0.0f);
    if (ghostText.isNotEmpty())
    {
        g.setColour (colours::lcdGhost);
        g.setFont (Fonts::mono (fontH));
        g.drawText (ghostText, tr, just, false);
    }
    DnoxLookAndFeel::drawGlowText (g, text, tr, Fonts::mono (fontH), colour, just, 0.7f);
    // glass reflection
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.06f), r.getX(), r.getY(), Colours::transparentWhite,
                                       r.getX(), r.getCentreY(), false));
    g.fillRoundedRectangle (r.reduced (2.0f).withHeight (r.getHeight() * 0.45f), 3.0f);
}

//==============================================================================
VuMeter::VuMeter (const String& l) : label (l)
{
    setOpaque (true);
}

void VuMeter::setLevel (float rms, float peak)
{
    // VU ballistics (~300 ms) on the linear value at ~30 Hz
    const float target = rms;
    const float cur = Decibels::decibelsToGain (needleDb, -80.0f);
    const float next = cur + (target - cur) * 0.22f;
    needleDb = Decibels::gainToDecibels (next, -80.0f);

    if (peak > 0.89f)  // ~ -1 dBFS
    {
        peakHold = 1.0f;
        peakTimer = 30;
    }
    else if (peakTimer > 0 && --peakTimer == 0)
        peakHold = 0.0f;

    // repaint only when the needle visibly moved
    const float shown = jlimit (-40.0f, 6.0f, needleDb);
    if (std::abs (shown - drawnDb) > 0.15f || peakHold != drawnPeak)
        repaint();
}

namespace
{
constexpr float kVuMin = -20.0f, kVuMax = 3.0f, kVuRef = -18.0f;  // 0 VU = -18 dBFS

float vuPos (float vu)
{
    const float v = std::pow (10.0f, vu / 20.0f);
    const float a = std::pow (10.0f, kVuMin / 20.0f), b = std::pow (10.0f, kVuMax / 20.0f);
    return jlimit (0.0f, 1.0f, (v - a) / (b - a));
}
} // namespace

void VuMeter::paintFace (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.fillAll (colours::panelLo);

    // bezel
    g.setGradientFill (ColourGradient (colours::metalHi.darker (0.2f), r.getX(), r.getY(), colours::metalLo.darker (0.6f),
                                       r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 7.0f);
    auto face = r.reduced (5.0f);
    g.setGradientFill (ColourGradient (Colour (0xff1c1527), face.getX(), face.getY(), Colour (0xff0b0910), face.getX(),
                                       face.getBottom(), false));
    g.fillRoundedRectangle (face, 5.0f);

    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (face.toNearestInt());

    const Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.38f);
    const float radius = face.getHeight() * 1.05f;
    const float a0 = degreesToRadians (-46.0f), a1 = degreesToRadians (46.0f);
    auto angleFor = [&] (float vu) { return a0 + vuPos (vu) * (a1 - a0); };

    // scale arcs
    {
        Path base, red;
        base.addCentredArc (pivot.x, pivot.y, radius * 0.86f, radius * 0.86f, 0.0f, a0, angleFor (0.0f), true);
        red.addCentredArc (pivot.x, pivot.y, radius * 0.86f, radius * 0.86f, 0.0f, angleFor (0.0f), a1, true);
        g.setColour (colours::cyan.withAlpha (0.85f));
        g.strokePath (base, PathStrokeType (1.6f));
        g.setColour (colours::magenta);
        g.strokePath (red, PathStrokeType (4.0f));
    }
    const int marks[] = { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 };
    g.setFont (Fonts::label (11.5f));
    for (int mi : marks)
    {
        const float m = (float) mi;
        const float a = angleFor (m);
        const auto p1 = pivot.getPointOnCircumference (radius * 0.86f, a);
        const auto p2 = pivot.getPointOnCircumference (radius * 0.93f, a);
        g.setColour (mi > 0 ? colours::magenta : colours::cyan);
        g.drawLine ({ p1, p2 }, 1.3f);
        if (mi == -20 || mi == -10 || mi == -5 || mi == -3 || mi == 0 || mi == 3)
        {
            const auto tp = pivot.getPointOnCircumference (radius * 1.01f, a);
            g.drawText (mi > 0 ? "+" + String (mi) : String (mi), Rectangle<float> (26, 12).withCentre (tp),
                        Justification::centred, false);
        }
    }
    DnoxLookAndFeel::drawGlowText (g, "VU", face.withTrimmedTop (face.getHeight() * 0.52f).withHeight (14.0f),
                                   Fonts::label (13.0f), colours::textDim, Justification::centred, 0.0f);
    DnoxLookAndFeel::drawGlowText (g, label, face.removeFromBottom (16.0f).translated (0, -2.0f), Fonts::label (13.0f),
                                   colours::cyan, Justification::centred, 0.4f);

    // glass
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.09f), r.getX(), r.getY(), Colours::transparentWhite,
                                       r.getX(), r.getCentreY(), false));
    g.fillRect (r.reduced (6.0f).withHeight (r.getHeight() * 0.4f));
}

void VuMeter::paint (Graphics& g)
{
    face.draw (g, getLocalBounds(), 0, [this] (Graphics& gf) { paintFace (gf); });

    auto r = getLocalBounds().toFloat();
    auto fr = r.reduced (5.0f);
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (fr.toNearestInt());
    const Point<float> pivot (fr.getCentreX(), fr.getBottom() + fr.getHeight() * 0.38f);
    const float radius = fr.getHeight() * 1.05f;
    const float a0 = degreesToRadians (-46.0f), a1 = degreesToRadians (46.0f);
    auto angleFor = [&] (float vu) { return a0 + vuPos (vu) * (a1 - a0); };

    // needle
    const float vu = needleDb - kVuRef;
    const float a = angleFor (jlimit (kVuMin - 2.0f, kVuMax + 0.5f, vu));
    const auto tip = pivot.getPointOnCircumference (radius * 0.95f, a);
    const auto tail = pivot.getPointOnCircumference (radius * 0.45f, a);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawLine ({ tail.translated (1.5f, 2.0f), tip.translated (1.5f, 2.0f) }, 2.0f);
    g.setColour (colours::cyan.withAlpha (0.3f));
    g.drawLine ({ tail, tip }, 4.5f);
    g.setColour (colours::text);
    g.drawLine ({ tail, tip }, 1.6f);

    // peak LED
    auto led = Rectangle<float> (7, 7).withPosition (getWidth() - 17.0f, 11.0f);
    g.setColour (peakHold > 0 ? colours::magenta : Colour (0xff3a1030));
    g.fillEllipse (led);
    if (peakHold > 0)
    {
        g.setColour (colours::magenta.withAlpha (0.35f));
        g.fillEllipse (led.expanded (3.0f));
    }

    drawnDb = jlimit (-40.0f, 6.0f, needleDb);
    drawnPeak = peakHold;
}

//==============================================================================
LedBar::LedBar (int segs, float maxV, String u) : segments (segs), maxValue (maxV), unit (std::move (u))
{
    setOpaque (true);
}

void LedBar::setValue (float v)
{
    v = jlimit (0.0f, maxValue, v);
    if (std::abs (v - value) > 0.05f)
    {
        value = v;
        repaint();
    }
}

void LedBar::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.fillAll (colours::panelLo);
    DnoxLookAndFeel::drawRecess (g, r, 4.0f);
    auto inner = r.reduced (6.0f, 6.0f);
    auto txt = inner.removeFromRight (54.0f);
    DnoxLookAndFeel::drawGlowText (g, String (value, 1) + " " + unit, txt, Fonts::mono (14.0f), colours::cyan,
                                   Justification::centredRight, 0.5f);
    inner.removeFromRight (6.0f);
    const float gap = 2.5f;
    const float w = (inner.getWidth() - gap * (float) (segments - 1)) / (float) segments;
    const int lit = roundToInt (value / maxValue * (float) segments);
    for (int i = 0; i < segments; ++i)
    {
        auto seg = Rectangle<float> (inner.getX() + (float) i * (w + gap), inner.getY(), w, inner.getHeight());
        const float t = (float) i / (float) (segments - 1);
        const auto c = t < 0.6f ? colours::cyan.interpolatedWith (colours::violet, t / 0.6f)
                                : colours::violet.interpolatedWith (colours::magenta, (t - 0.6f) / 0.4f);
        if (i < lit)
        {
            g.setColour (c.withAlpha (0.3f));
            g.fillRoundedRectangle (seg.expanded (1.5f), 2.0f);
            g.setColour (c);
        }
        else
            g.setColour (c.withAlpha (0.12f));
        g.fillRoundedRectangle (seg, 1.5f);
    }
}

//==============================================================================
void ActivityScope::setData (const float* o, const float* rm, int count)
{
    bool changed = (int) out.size() != count;
    for (int i = 0; i < count && ! changed; ++i)
        changed = std::abs (out[(size_t) i] - o[i]) > 1e-5f || std::abs (rem[(size_t) i] - rm[i]) > 1e-5f;
    if (! changed)
        return;  // nothing moved (e.g. transport stopped): no repaint
    out.assign (o, o + count);
    rem.assign (rm, rm + count);
    repaint();
}

void ActivityScope::paint (Graphics& g)
{
    const auto bounds = getLocalBounds();
    const auto r = bounds.toFloat();
    const auto screen = r.reduced (9.0f);

    back.draw (g, bounds, 0, [r, screen] (Graphics& gb) {
        gb.fillAll (colours::panelLo);
        gb.setGradientFill (ColourGradient (Colour (0xff3b3546), r.getX(), r.getY(), Colour (0xff0f0d13), r.getX(), r.getBottom(), false));
        gb.fillRoundedRectangle (r, 10.0f);
        gb.setGradientFill (ColourGradient (Colour (0xff0b2a30), screen.getCentreX(), screen.getCentreY(), Colour (0xff030b0d),
                                            screen.getX(), screen.getY(), true));
        gb.fillRoundedRectangle (screen, 14.0f);
        Path clip;
        clip.addRoundedRectangle (screen, 14.0f);
        gb.reduceClipRegion (clip);
        gb.setColour (colours::cyan.withAlpha (0.10f));
        for (int i = 1; i < 10; ++i)
            gb.drawVerticalLine (roundToInt (screen.getX() + screen.getWidth() * (float) i / 10.0f), screen.getY(), screen.getBottom());
        for (int i = 1; i < 6; ++i)
            gb.drawHorizontalLine (roundToInt (screen.getY() + screen.getHeight() * (float) i / 6.0f), screen.getX(), screen.getRight());
        gb.setColour (colours::cyan.withAlpha (0.22f));
        gb.drawHorizontalLine (roundToInt (screen.getCentreY()), screen.getX(), screen.getRight());
    });

    const int n = (int) out.size();
    if (n > 1)
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (screen.toNearestInt());
        const float cy = screen.getCentreY();
        const float hh = screen.getHeight() * 0.46f;
        auto toH = [] (float v) { return jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (v, -60.0f) + 60.0f) / 60.0f); };
        auto build = [&] (const std::vector<float>& d) {
            Path p;
            p.preallocateSpace (n * 6 + 8);
            p.startNewSubPath (screen.getX(), cy);
            for (int i = 0; i < n; ++i)
                p.lineTo (screen.getX() + screen.getWidth() * (float) i / (float) (n - 1), cy - toH (d[(size_t) i]) * hh);
            for (int i = n - 1; i >= 0; --i)
                p.lineTo (screen.getX() + screen.getWidth() * (float) i / (float) (n - 1), cy + toH (d[(size_t) i]) * hh);
            p.closeSubPath();
            return p;
        };
        const auto pr = build (rem);
        g.setColour (colours::violet.withAlpha (0.35f));
        g.fillPath (pr);
        g.setColour (colours::violet.withAlpha (0.8f));
        g.strokePath (pr, PathStrokeType (1.0f));
        if (! noiseMode)
        {
            const auto po = build (out);
            g.setColour (colours::cyan.withAlpha (0.18f));
            g.fillPath (po);
            g.setColour (colours::cyan.withAlpha (0.35f));
            g.strokePath (po, PathStrokeType (3.0f));
            g.setColour (colours::cyan);
            g.strokePath (po, PathStrokeType (1.2f));
        }
    }

    overlay.draw (g, bounds, noiseMode ? 1 : 0, [screen, nm = noiseMode] (Graphics& go) {
        Path clip;
        clip.addRoundedRectangle (screen, 14.0f);
        go.reduceClipRegion (clip);
        go.setColour (Colours::black.withAlpha (0.18f));
        for (float y = screen.getY(); y < screen.getBottom(); y += 3.0f)
            go.drawHorizontalLine ((int) y, screen.getX(), screen.getRight());
        go.setGradientFill (ColourGradient (Colours::transparentBlack, screen.getCentreX(), screen.getCentreY(),
                                            Colours::black.withAlpha (0.55f), screen.getX(), screen.getY(), true));
        go.fillRect (screen);
        auto lg = screen.reduced (12.0f, 8.0f).removeFromTop (14.0f);
        go.setFont (Fonts::mono (12.0f));
        go.setColour (colours::cyan);
        go.drawText (nm ? "" : "- OUTPUT", lg, Justification::centredLeft, false);
        go.setColour (colours::violet);
        go.drawText ("- REMOVED NOISE", lg, Justification::centredRight, false);
    });
}

//==============================================================================
void Terminal::setLines (const StringArray& l)
{
    if (l != lines)
    {
        lines = l;
        repaint();
    }
}

void Terminal::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    DnoxLookAndFeel::drawRecess (g, r, 5.0f);
    auto tr = r.reduced (10.0f, 8.0f);
    const float lh = 16.0f;
    for (int i = 0; i < lines.size(); ++i)
    {
        auto line = tr.removeFromTop (lh);
        const bool highlight = lines[i].startsWith (">");
        DnoxLookAndFeel::drawGlowText (g, lines[i], line, Fonts::mono (13.5f),
                                       highlight ? colours::cyan : colours::cyan.withAlpha (0.72f),
                                       Justification::centredLeft, highlight ? 0.5f : 0.0f);
    }
    g.setColour (Colours::black.withAlpha (0.15f));
    for (float y = r.getY() + 2; y < r.getBottom(); y += 3.0f)
        g.drawHorizontalLine ((int) y, r.getX() + 2, r.getRight() - 2);
}

} // namespace dnox::ui
