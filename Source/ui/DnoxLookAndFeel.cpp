// Alpha D-NOX - look & feel implementation.
#include "DnoxLookAndFeel.h"

#include "DnoxAssets.h"

namespace dnox::ui
{
using namespace juce;

//==============================================================================
namespace
{
Typeface::Ptr loadTypeface (const char* data, int size)
{
    return Typeface::createSystemTypefaceFor (data, (size_t) size);
}

struct TypefaceCache
{
    Typeface::Ptr logo = loadTypeface (DnoxAssets::BlackOpsOneRegular_ttf, DnoxAssets::BlackOpsOneRegular_ttfSize);
    Typeface::Ptr bold = loadTypeface (DnoxAssets::RajdhaniBold_ttf, DnoxAssets::RajdhaniBold_ttfSize);
    Typeface::Ptr semi = loadTypeface (DnoxAssets::RajdhaniSemiBold_ttf, DnoxAssets::RajdhaniSemiBold_ttfSize);
    Typeface::Ptr mono = loadTypeface (DnoxAssets::ShareTechMonoRegular_ttf, DnoxAssets::ShareTechMonoRegular_ttfSize);
};

TypefaceCache& typefaces()
{
    static TypefaceCache cache;
    return cache;
}

Font makeFont (Typeface::Ptr tf, float h, float kerning = 0.0f)
{
    return Font (FontOptions (tf).withHeight (h).withKerningFactor (kerning));
}
} // namespace

Font Fonts::logo (float h) { return makeFont (typefaces().logo, h, 0.04f); }
Font Fonts::label (float h) { return makeFont (typefaces().bold, h, 0.08f); }
Font Fonts::labelSemi (float h) { return makeFont (typefaces().semi, h, 0.05f); }
Font Fonts::mono (float h) { return makeFont (typefaces().mono, h, 0.02f); }

//==============================================================================
DnoxLookAndFeel::DnoxLookAndFeel()
{
    setColour (Slider::textBoxTextColourId, colours::cyan);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (TextButton::textColourOffId, colours::textDim);
    setColour (TextButton::textColourOnId, colours::cyan);
    setColour (TooltipWindow::backgroundColourId, colours::lcdBg);
    setColour (TooltipWindow::textColourId, colours::cyan);
    setColour (TooltipWindow::outlineColourId, colours::cyanDim);
}

void DnoxLookAndFeel::drawGlowText (Graphics& g, const String& text, Rectangle<float> r, Font f,
                                    Colour c, Justification j, float glow)
{
    g.setFont (f);
    if (glow > 0.0f)
    {
        g.setColour (c.withAlpha (glow * 0.35f));
        for (auto d : { Point<float> (-1.2f, 0), Point<float> (1.2f, 0), Point<float> (0, -1.2f), Point<float> (0, 1.2f) })
            g.drawText (text, r.translated (d.x, d.y), j, false);
        g.setColour (c.withAlpha (glow * 0.18f));
        for (auto d : { Point<float> (-2.2f, 0), Point<float> (2.2f, 0), Point<float> (0, -2.2f), Point<float> (0, 2.2f) })
            g.drawText (text, r.translated (d.x, d.y), j, false);
    }
    g.setColour (c);
    g.drawText (text, r, j, false);
}

void DnoxLookAndFeel::drawScrew (Graphics& g, Point<float> c, float rad, float angle)
{
    auto r = Rectangle<float> (rad * 2, rad * 2).withCentre (c);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillEllipse (r.translated (0.6f, 1.0f));
    g.setGradientFill (ColourGradient (colours::metalHi, r.getX(), r.getY(), colours::metalLo, r.getRight(), r.getBottom(), false));
    g.fillEllipse (r);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.drawEllipse (r, 0.8f);
    Path slot;
    slot.addRectangle (-rad * 0.75f, -rad * 0.14f, rad * 1.5f, rad * 0.28f);
    g.setColour (Colour (0xff2a2730));
    g.fillPath (slot, AffineTransform::rotation (angle).translated (c));
}

void DnoxLookAndFeel::drawRecess (Graphics& g, Rectangle<float> r, float corner)
{
    g.setColour (Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (r.translated (0, 1.0f), corner, 1.0f);
    g.setColour (colours::lcdBg);
    g.fillRoundedRectangle (r, corner);
    g.setColour (Colours::black.withAlpha (0.8f));
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.4f);
    // inner shadow at the top
    ColourGradient sh (Colours::black.withAlpha (0.55f), r.getX(), r.getY(), Colours::transparentBlack, r.getX(), r.getY() + 10.0f, false);
    g.setGradientFill (sh);
    g.fillRoundedRectangle (r.withHeight (jmin (12.0f, r.getHeight())), corner);
}

void DnoxLookAndFeel::drawPanel (Graphics& g, Rectangle<float> r, const String& title)
{
    const float corner = 8.0f;
    // drop shadow
    g.setColour (Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (r.translated (0, 3.0f), corner);
    // body
    g.setGradientFill (ColourGradient (colours::panelHi, r.getX(), r.getY(), colours::panelLo, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, corner);
    // fine diagonal texture
    {
        Graphics::ScopedSaveState s (g);
        Path clip;
        clip.addRoundedRectangle (r, corner);
        g.reduceClipRegion (clip);
        g.setColour (Colours::white.withAlpha (0.025f));
        for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 6.0f)
            g.drawLine (x, r.getBottom(), x + r.getHeight(), r.getY(), 1.0f);
    }
    g.setColour (colours::panelEdge.withAlpha (0.9f));
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.2f);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (r.reduced (2.5f), corner - 2.0f, 1.0f);

    if (title.isNotEmpty())
    {
        auto hr = r.reduced (8.0f, 7.0f).removeFromTop (22.0f);
        g.setColour (colours::header);
        g.fillRoundedRectangle (hr, 4.0f);
        g.setColour (colours::panelEdge.withAlpha (0.5f));
        g.drawRoundedRectangle (hr, 4.0f, 1.0f);
        drawGlowText (g, title, hr, Fonts::label (17.0f), colours::cyan, Justification::centred, 0.5f);
    }

    const float s = 4.2f;
    drawScrew (g, { r.getX() + 9.0f, r.getBottom() - 9.0f }, s, 0.6f);
    drawScrew (g, { r.getRight() - 9.0f, r.getBottom() - 9.0f }, s, 2.1f);
}

//==============================================================================
void DnoxLookAndFeel::drawKnurledKnob (Graphics& g, Rectangle<float> r, float angle, bool big)
{
    const auto c = r.getCentre();
    const float rad = r.getWidth() * 0.5f;

    // shadow
    g.setColour (Colours::black.withAlpha (0.6f));
    g.fillEllipse (r.translated (0, rad * 0.08f).expanded (rad * 0.04f));

    // knurled rubber skirt
    g.setGradientFill (ColourGradient (Colour (0xff3a3542), c.x, r.getY(), Colour (0xff0e0c12), c.x, r.getBottom(), false));
    g.fillEllipse (r);
    {
        const int teeth = big ? 72 : 40;
        g.setColour (Colours::black.withAlpha (0.55f));
        for (int i = 0; i < teeth; ++i)
        {
            const float a = angle + MathConstants<float>::twoPi * (float) i / (float) teeth;
            const auto p1 = c.getPointOnCircumference (rad * 0.80f, a);
            const auto p2 = c.getPointOnCircumference (rad * 0.98f, a);
            g.drawLine ({ p1, p2 }, big ? 1.4f : 1.1f);
        }
        g.setColour (Colours::white.withAlpha (0.06f));
        for (int i = 0; i < teeth; ++i)
        {
            const float a = angle + MathConstants<float>::twoPi * ((float) i + 0.5f) / (float) teeth;
            const auto p1 = c.getPointOnCircumference (rad * 0.80f, a);
            const auto p2 = c.getPointOnCircumference (rad * 0.98f, a);
            g.drawLine ({ p1, p2 }, 0.8f);
        }
    }

    // metallic cap
    const auto cap = r.reduced (rad * 0.22f);
    ColourGradient metal (colours::metalHi, cap.getX(), cap.getY(), colours::metalLo, cap.getRight(), cap.getBottom(), false);
    metal.addColour (0.45, Colour (0xffa9a7b4));
    g.setGradientFill (metal);
    g.fillEllipse (cap);
    // brushed rings
    g.setColour (Colours::white.withAlpha (0.07f));
    for (float k = 0.2f; k < 1.0f; k += 0.12f)
        g.drawEllipse (cap.reduced (cap.getWidth() * 0.5f * (1.0f - k)), 0.6f);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawEllipse (cap, 1.0f);

    // inner violet dome
    const auto dome = cap.reduced (cap.getWidth() * (big ? 0.18f : 0.22f));
    g.setGradientFill (ColourGradient (colours::panelHi.brighter (0.4f), dome.getX(), dome.getY(), colours::panelLo.darker (0.4f), dome.getRight(), dome.getBottom(), false));
    g.fillEllipse (dome);
    g.setColour (Colours::black.withAlpha (0.4f));
    g.drawEllipse (dome, 0.8f);

    if (big)
    {
        Graphics::ScopedSaveState s (g);
        g.addTransform (AffineTransform::rotation (angle, c.x, c.y));
        drawGlowText (g, "D-NOX", dome.withSizeKeepingCentre (dome.getWidth(), dome.getHeight() * 0.4f),
                      Fonts::logo (dome.getHeight() * 0.22f), colours::text, Justification::centred, 0.0f);
    }

    // pointer
    const auto p1 = c.getPointOnCircumference (rad * (big ? 0.66f : 0.30f), angle);
    const auto p2 = c.getPointOnCircumference (rad * 0.95f, angle);
    g.setColour (colours::cyan.withAlpha (0.25f));
    g.drawLine ({ p1, p2 }, big ? 7.0f : 5.0f);
    g.setColour (colours::cyan);
    g.drawLine ({ p1, p2 }, big ? 3.0f : 2.2f);
}

void DnoxLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                        float startAngle, float endAngle, Slider& s)
{
    const auto style = s.getProperties()["knob"].toString();
    const bool big = style == "big";
    const bool small = style == "small";
    const bool enabled = s.isEnabled();

    auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float size = jmin (bounds.getWidth(), bounds.getHeight());
    auto area = bounds.withSizeKeepingCentre (size, size);
    const auto c = area.getCentre();
    const float R = size * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    // scale
    const float tickOuter = R * 0.98f;
    const float tickInner = big ? R * 0.90f : R * 0.86f;
    const int ticks = big ? 51 : (small ? 11 : 21);
    for (int i = 0; i < ticks; ++i)
    {
        const float t = (float) i / (float) (ticks - 1);
        const float a = startAngle + t * (endAngle - startAngle);
        const bool major = big ? (i % 5 == 0) : (i % (small ? 5 : 5) == 0);
        const float ri = major ? tickInner - R * 0.03f : tickInner;
        g.setColour ((t <= pos + 1e-4f ? colours::cyan : colours::textDim).withAlpha (major ? 0.95f : 0.55f));
        g.drawLine ({ c.getPointOnCircumference (ri, a), c.getPointOnCircumference (tickOuter, a) }, major ? 1.6f : 1.0f);
    }

    if (big)
    {
        // numerals 0..10
        const float rn = R * 0.79f;
        for (int i = 0; i <= 10; ++i)
        {
            const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
            const auto p = c.getPointOnCircumference (rn, a);
            auto tr = Rectangle<float> (26, 16).withCentre (p);
            g.setColour (colours::text.withAlpha (0.85f));
            g.setFont (Fonts::label (15.0f));
            g.drawText (String (i), tr, Justification::centred, false);
        }
    }

    // value arc
    {
        const float ra = big ? R * 0.70f : R * 0.80f;
        Path track, arc;
        track.addCentredArc (c.x, c.y, ra, ra, 0.0f, startAngle, endAngle, true);
        g.setColour (Colours::black.withAlpha (0.45f));
        g.strokePath (track, PathStrokeType (big ? 6.0f : 3.5f, PathStrokeType::curved, PathStrokeType::rounded));
        if (pos > 0.001f)
        {
            arc.addCentredArc (c.x, c.y, ra, ra, 0.0f, startAngle, angle, true);
            ColourGradient grad (colours::violet, c.x - R, c.y + R, colours::cyan, c.x + R, c.y - R, false);
            ColourGradient glow (colours::violet.withAlpha (0.28f), c.x - R, c.y + R, colours::cyan.withAlpha (0.28f), c.x + R, c.y - R, false);
            g.setGradientFill (glow);
            g.strokePath (arc, PathStrokeType (big ? 12.0f : 7.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setGradientFill (grad);
            g.strokePath (arc, PathStrokeType (big ? 4.0f : 2.4f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    }

    const float knobScale = big ? 0.58f : (small ? 0.64f : 0.62f);
    drawKnurledKnob (g, area.withSizeKeepingCentre (size * knobScale, size * knobScale), angle, big);

    if (! enabled)
    {
        g.setColour (colours::chassis.withAlpha (0.45f));
        g.fillEllipse (area);
    }
}

//==============================================================================
void DnoxLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    const auto kind = b.getProperties()["kind"].toString();

    if (kind == "power")
    {
        auto e = r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight()), jmin (r.getWidth(), r.getHeight()));
        g.setColour (Colours::black.withAlpha (0.6f));
        g.fillEllipse (e.translated (0, 1.5f));
        g.setGradientFill (ColourGradient (Colour (0xff3b3546), e.getX(), e.getY(), Colour (0xff121016), e.getX(), e.getBottom(), false));
        g.fillEllipse (e);
        g.setColour (colours::panelEdge.withAlpha (0.8f));
        g.drawEllipse (e.reduced (0.5f), 1.2f);
        return;
    }

    g.setColour (Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (r.translated (0, 1.5f), 4.0f);
    auto top = down ? Colour (0xff1a1622) : Colour (0xff3a3446);
    auto bot = down ? Colour (0xff2a2434) : Colour (0xff17141d);
    if (highlighted && ! down)
        top = top.brighter (0.15f);
    g.setGradientFill (ColourGradient (top, r.getX(), r.getY(), bot, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (on ? colours::cyan.withAlpha (0.55f) : Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);

    if (kind == "led")
    {
        auto led = Rectangle<float> (8.0f, 8.0f).withCentre ({ r.getX() + 11.0f, r.getCentreY() });
        if (on)
        {
            g.setColour (colours::cyan.withAlpha (0.3f));
            g.fillEllipse (led.expanded (3.0f));
            g.setColour (colours::cyan);
        }
        else
            g.setColour (Colour (0xff0d2a2e));
        g.fillEllipse (led);
    }

    if (kind == "lamp")
    {
        auto led = r.reduced (r.getWidth() * 0.28f, 0).removeFromTop (5.0f).translated (0, 4.0f);
        if (on)
        {
            g.setColour (colours::cyan.withAlpha (0.3f));
            g.fillRoundedRectangle (led.expanded (3.0f, 2.5f), 3.0f);
            g.setColour (colours::cyan);
        }
        else
        {
            g.setColour (Colour (0xff0d2a2e));
        }
        g.fillRoundedRectangle (led, 2.0f);
    }
}

Font DnoxLookAndFeel::getTextButtonFont (TextButton&, int h)
{
    return Fonts::label (jmin (17.0f, (float) h * 0.5f));
}

void DnoxLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool down)
{
    auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    const auto kind = b.getProperties()["kind"].toString();
    const auto col = on ? colours::cyan : colours::textDim;

    if (kind == "arrowL" || kind == "arrowR")
    {
        Path p;
        const auto c = r.getCentre().translated (0, down ? 1.0f : 0.0f);
        const float s = jmin (r.getWidth(), r.getHeight()) * 0.22f;
        if (kind == "arrowL")
            p.addTriangle (c.x - s, c.y, c.x + s * 0.8f, c.y - s, c.x + s * 0.8f, c.y + s);
        else
            p.addTriangle (c.x + s, c.y, c.x - s * 0.8f, c.y - s, c.x - s * 0.8f, c.y + s);
        g.setColour (colours::cyan);
        g.fillPath (p);
        return;
    }
    if (kind == "play")
    {
        const auto c = r.getCentre().translated (0, down ? 1.0f : 0.0f);
        const float sz = jmin (r.getWidth(), r.getHeight()) * 0.22f;
        const auto col2 = b.isEnabled() ? colours::cyan : colours::cyanDim;
        Path p;
        if (on)
            p.addRectangle (c.x - sz * 0.8f, c.y - sz * 0.8f, sz * 1.6f, sz * 1.6f);
        else
            p.addTriangle (c.x - sz * 0.7f, c.y - sz, c.x - sz * 0.7f, c.y + sz, c.x + sz, c.y);
        g.setColour (col2.withAlpha (0.3f));
        g.strokePath (p, PathStrokeType (4.0f));
        g.setColour (col2);
        g.fillPath (p);
        return;
    }
    if (kind == "power")
    {
        const auto e = r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight()), jmin (r.getWidth(), r.getHeight())).reduced (r.getHeight() * 0.27f);
        const auto c = e.getCentre();
        const auto lit = on ? colours::magenta : colours::cyan;  // ON = bypassed
        Path arc;
        arc.addCentredArc (c.x, c.y, e.getWidth() * 0.5f, e.getHeight() * 0.5f, 0.0f, 0.75f, MathConstants<float>::twoPi - 0.75f, true);
        for (float w : { 6.0f, 2.2f })
        {
            g.setColour (w > 3.0f ? lit.withAlpha (0.25f) : lit);
            g.strokePath (arc, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
            g.drawLine (c.x, e.getY() - 1.0f, c.x, c.y, w);
        }
        return;
    }

    auto tr = r;
    if (kind == "led")
    {
        drawGlowText (g, b.getButtonText(), tr.withTrimmedLeft (21.0f).translated (0, down ? 1.0f : 0.0f), Fonts::label (15.0f),
                      col, Justification::centredLeft, on ? 0.5f : 0.0f);
        return;
    }
    if (kind == "lamp")
        tr = tr.withTrimmedTop (8.0f);
    drawGlowText (g, b.getButtonText(), tr.translated (0, down ? 1.0f : 0.0f), getTextButtonFont (b, b.getHeight()), col,
                  Justification::centred, on ? 0.6f : 0.0f);
}

Label* DnoxLookAndFeel::createSliderTextBox (Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (Fonts::mono (14.0f));
    l->setColour (Label::textColourId, colours::cyan);
    l->setColour (Label::backgroundColourId, Colours::transparentBlack);
    l->setColour (Label::outlineColourId, Colours::transparentBlack);
    return l;
}

} // namespace dnox::ui
