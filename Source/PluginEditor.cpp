// Alpha D-NOX - editor implementation.
#include "PluginEditor.h"
#include "Parameters.h"

using namespace juce;
using namespace dnox::ui;

namespace layoutRects
{
// all coordinates at the 1000 x 640 base size
const Rectangle<float> topBar { 0, 0, 1000, 84 };
const Rectangle<float> panelCore { 14, 92, 372, 320 };
const Rectangle<float> panelLevels { 396, 92, 250, 320 };
const Rectangle<float> panelScope { 656, 92, 330, 320 };
const Rectangle<float> panelBands { 14, 422, 744, 206 };
const Rectangle<float> panelSystem { 768, 422, 218, 206 };
} // namespace layoutRects

//==============================================================================
AlphaDnoxEditor::Content::Content()
{
    setOpaque (true);
    noise = Image (Image::ARGB, 128, 128, true);
    Random rnd (1234);
    for (int y = 0; y < 128; ++y)
        for (int x = 0; x < 128; ++x)
        {
            const auto v = (uint8) rnd.nextInt (256);
            noise.setPixelAt (x, y, Colour (v, v, v).withAlpha ((uint8) 9));
        }
}

void AlphaDnoxEditor::Content::paint (Graphics& g)
{
    background.draw (g, getLocalBounds(), musicMode ? 1 : 0, [this] (Graphics& gb) { paintBackground (gb); });
}

void AlphaDnoxEditor::Content::paintBackground (Graphics& g)
{
    using namespace layoutRects;
    const auto r = getLocalBounds().toFloat();

    // chassis
    g.setGradientFill (ColourGradient (colours::chassisHi, 0, 0, colours::chassis, 0, r.getBottom(), false));
    g.fillRect (r);
    g.setTiledImageFill (noise, 0, 0, 1.0f);
    g.fillRect (r);

    // top bar plate
    {
        auto tb = topBar.reduced (6.0f, 6.0f);
        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (tb.translated (0, 2.0f), 6.0f);
        g.setGradientFill (ColourGradient (Colour (0xff302a3b), tb.getX(), tb.getY(), Colour (0xff1c1823), tb.getX(), tb.getBottom(), false));
        g.fillRoundedRectangle (tb, 6.0f);
        g.setColour (colours::panelEdge.withAlpha (0.35f));
        g.drawRoundedRectangle (tb.reduced (0.5f), 6.0f, 1.0f);
        DnoxLookAndFeel::drawScrew (g, { tb.getX() + 9, tb.getY() + 9 }, 4.0f, 0.3f);
        DnoxLookAndFeel::drawScrew (g, { tb.getX() + 9, tb.getBottom() - 9 }, 4.0f, 1.3f);
        DnoxLookAndFeel::drawScrew (g, { tb.getRight() - 9, tb.getY() + 9 }, 4.0f, 2.3f);
        DnoxLookAndFeel::drawScrew (g, { tb.getRight() - 9, tb.getBottom() - 9 }, 4.0f, 0.9f);

        // logo
        auto logo = Rectangle<float> (28, 10, 340, 46);
        g.setFont (Fonts::logo (44.0f));
        g.setColour (Colours::black.withAlpha (0.6f));
        g.drawText ("ALPHA D-NOX", logo.translated (2, 3), Justification::centredLeft, false);
        ColourGradient lg (colours::text, logo.getX(), logo.getY(), Colour (0xffb9a6d6), logo.getX(), logo.getBottom(), false);
        g.setGradientFill (lg);
        g.drawText ("ALPHA D-NOX", logo, Justification::centredLeft, false);
        // cyan underline accent
        g.setGradientFill (ColourGradient (colours::cyan, 30, 0, colours::violet, 360, 0, false));
        g.fillRect (30.0f, 58.0f, 210.0f, 2.0f);
        DnoxLookAndFeel::drawGlowText (g, "NEURAL VOICE DENOISER  /  MUSIC RESTORER", { 30, 60, 340, 16 }, Fonts::label (13.0f),
                                       colours::cyan, Justification::centredLeft, 0.3f);

        DnoxLookAndFeel::drawGlowText (g, "PRESET", { 380, 4, 120, 14 }, Fonts::label (12.0f), colours::textDim,
                                       Justification::centredLeft, 0.0f);
        DnoxLookAndFeel::drawGlowText (g, "BYPASS", { 812, 60, 80, 16 }, Fonts::label (13.0f), colours::text,
                                       Justification::centred, 0.0f);

        // vent grill
        auto vent = Rectangle<float> (902, 16, 76, 52);
        DnoxLookAndFeel::drawRecess (g, vent, 5.0f);
        for (int i = 0; i < 9; ++i)
        {
            auto slot = Rectangle<float> (vent.getX() + 7 + (float) i * 7.0f, vent.getY() + 7, 3.5f, vent.getHeight() - 14);
            g.setColour (Colour (0xff3a3446));
            g.fillRoundedRectangle (slot.translated (0, 1), 1.5f);
            g.setColour (Colours::black);
            g.fillRoundedRectangle (slot, 1.5f);
        }
    }

    DnoxLookAndFeel::drawPanel (g, panelCore, musicMode ? "RESTORE CORE  -  MUSIC" : "NEURAL CORE  -  VOICE");
    DnoxLookAndFeel::drawPanel (g, panelLevels, "LEVELS");
    DnoxLookAndFeel::drawPanel (g, panelScope, "MONITOR SCOPE");
    DnoxLookAndFeel::drawPanel (g, panelBands, "MULTIBAND SHAPING");
    DnoxLookAndFeel::drawPanel (g, panelSystem, "SYSTEM");

    auto label = [&] (const String& t, Rectangle<float> rr, Justification j = Justification::centred) {
        DnoxLookAndFeel::drawGlowText (g, t, rr, Fonts::label (14.0f), colours::text, j, 0.0f);
    };
    label ("SOURCE", { 294, 126, 86, 18 });
    label ("CHARACTER", { 294, 214, 86, 18 });
    label ("RESTORE", { 294, 300, 86, 18 });
    label ("NOISE REMOVED", { 408, 344, 226, 16 });
    label ("LISTEN", { 668, 346, 72, 46 });
    label ("MODE", { 28, 452, 108, 16 });
    label ("REDUCTION AMOUNT PER BAND", { 150, 452, 596, 16 });

    // band separators
    g.setColour (Colours::black.withAlpha (0.35f));
    g.drawVerticalLine (142, 456.0f, 612.0f);
    g.setColour (colours::panelEdge.withAlpha (0.25f));
    g.drawVerticalLine (143, 456.0f, 612.0f);

    DnoxLookAndFeel::drawGlowText (g, "alpha audio", { 780, 598, 196, 18 }, Fonts::logo (15.0f), colours::textDim,
                                   Justification::centredRight, 0.0f);
}

//==============================================================================
AlphaDnoxEditor::AlphaDnoxEditor (AlphaDnoxProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    using namespace dnox::params;
    setLookAndFeel (&lnf);
    content.setLookAndFeel (&lnf);
    addAndMakeVisible (content);

    auto attach = [this] (Slider& s, const String& id) {
        sliderAttachments.push_back (std::make_unique<SliderAttachment> (proc.apvts, id, s));
    };

    // top bar
    content.addAndMakeVisible (presetLcd);
    presetLcd.addMouseListener (this, false);
    presetLcd.setMouseCursor (MouseCursor::PointingHandCursor);
    prevBtn.getProperties().set ("kind", "arrowL");
    nextBtn.getProperties().set ("kind", "arrowR");
    prevBtn.onClick = [this] { stepPreset (-1); };
    nextBtn.onClick = [this] { stepPreset (+1); };
    content.addAndMakeVisible (prevBtn);
    content.addAndMakeVisible (nextBtn);

    content.addAndMakeVisible (outKnob);
    attach (outKnob.slider, output);
    outKnob.slider.setDoubleClickReturnValue (true, 0.0);
    outKnob.slider.setTooltip ("Output gain");

    bypassBtn.getProperties().set ("kind", "power");
    bypassBtn.setClickingTogglesState (true);
    bypassBtn.setTooltip ("Bypass (latency stays compensated)");
    content.addAndMakeVisible (bypassBtn);
    bypassAttachment = std::make_unique<ButtonAttachment> (proc.apvts, bypass, bypassBtn);

    // neural core
    content.addAndMakeVisible (dnoxKnob);
    attach (dnoxKnob.slider, amount);
    dnoxKnob.slider.setDoubleClickReturnValue (true, 70.0);
    dnoxKnob.slider.setTooltip ("D-NOX: how much noise is removed");
    content.addAndMakeVisible (dnoxLcd);

    for (auto* b : { &voiceBtn, &musicBtn, &naturalBtn, &focusBtn })
    {
        b->getProperties().set ("kind", "lamp");
        content.addAndMakeVisible (b);
    }
    voiceBtn.onClick = [this] { setChoice (source, 0); };
    musicBtn.onClick = [this] { setChoice (source, 1); };
    voiceBtn.setTooltip ("VOICE: neural speech denoiser (dialogue, vocals, podcasts)");
    musicBtn.setTooltip ("MUSIC: restoration for old songs and recordings (hiss, clicks, hum) - keeps the music");
    naturalBtn.onClick = [this] { setChoice (character, 0); };
    focusBtn.onClick = [this] { setChoice (character, 1); };
    naturalBtn.setTooltip ("Transparent / gentle");
    focusBtn.setTooltip ("Stronger reduction");

    const char* toggleIds[] = { dehiss, declick, dehum };
    juce::TextButton* toggles[] = { &hissBtn, &clickBtn, &humBtn };
    const char* tips[] = { "DE-HISS: removes steady hiss and surface noise",
                           "DE-CLICK: repairs clicks, pops and crackle",
                           "DE-HUM: removes 50/60 Hz mains hum (auto-detected)" };
    for (int i = 0; i < 3; ++i)
    {
        toggles[i]->getProperties().set ("kind", "led");
        toggles[i]->setClickingTogglesState (true);
        toggles[i]->setTooltip (tips[i]);
        content.addAndMakeVisible (toggles[i]);
        toggleAttachments.push_back (std::make_unique<ButtonAttachment> (proc.apvts, toggleIds[i], *toggles[i]));
    }

    // levels
    content.addAndMakeVisible (vuIn);
    content.addAndMakeVisible (vuOut);
    content.addAndMakeVisible (reductionBar);

    // scope
    content.addAndMakeVisible (scope);
    for (auto* b : { &listenOutBtn, &listenNoiseBtn })
    {
        b->getProperties().set ("kind", "lamp");
        content.addAndMakeVisible (b);
    }
    listenOutBtn.onClick = [this] { setChoice (listen, 0); };
    listenNoiseBtn.onClick = [this] { setChoice (listen, 1); };
    listenNoiseBtn.setTooltip ("Listen only to the noise being removed");

    // multiband
    for (auto* b : { &broadBtn, &multiBtn })
    {
        b->getProperties().set ("kind", "lamp");
        content.addAndMakeVisible (b);
    }
    broadBtn.onClick = [this] { setChoice (mode, 0); };
    multiBtn.onClick = [this] { setChoice (mode, 1); };

    for (int i = 0; i < kNumBands; ++i)
    {
        bandKnobs[i] = std::make_unique<LabeledKnob> (bandNames[i], "medium", true);
        bandKnobs[i]->formatter = [] (double v) { return String (roundToInt (v)) + "%"; };
        bandKnobs[i]->slider.setDoubleClickReturnValue (true, 100.0);
        content.addAndMakeVisible (*bandKnobs[i]);
        attach (bandKnobs[i]->slider, band (i));
    }
    for (int i = 0; i < kNumXovers; ++i)
    {
        xoverKnobs[i] = std::make_unique<LabeledKnob> ("X" + String (i + 1), "small", true);
        xoverKnobs[i]->formatter = [] (double v) { return formatHz ((float) v); };
        xoverKnobs[i]->slider.setDoubleClickReturnValue (true, xoverDefault[i]);
        xoverKnobs[i]->slider.setTooltip ("Crossover frequency");
        content.addAndMakeVisible (*xoverKnobs[i]);
        attach (xoverKnobs[i]->slider, xover (i));
    }

    content.addAndMakeVisible (terminal);

    if (proc.isStandaloneApp())
    {
        baseHeight = kBaseHeight + kAppBarHeight;
        fileBar = std::make_unique<FileBar> (proc);
        content.addAndMakeVisible (*fileBar);
    }
    tooltips = std::make_unique<TooltipWindow> (this, 600);

    layout();

    setResizable (true, true);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) kBaseWidth / (double) baseHeight);
    setResizeLimits (700, 700 * baseHeight / kBaseWidth, 1600, 1600 * baseHeight / kBaseWidth);
    setSize (kBaseWidth, baseHeight);

    timerCallback();
    startTimerHz (30);
}

AlphaDnoxEditor::~AlphaDnoxEditor()
{
    stopTimer();
    content.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void AlphaDnoxEditor::layout()
{
    content.setBounds (0, 0, kBaseWidth, baseHeight);
    if (fileBar != nullptr)
        fileBar->setBounds (14, kBaseHeight - 2, 972, kAppBarHeight - 10);

    presetLcd.setBounds (380, 20, 262, 38);
    prevBtn.setBounds (650, 20, 38, 38);
    nextBtn.setBounds (692, 20, 38, 38);
    outKnob.setBounds (744, 6, 72, 74);
    bypassBtn.setBounds (830, 12, 46, 46);

    dnoxKnob.setBounds (32, 120, 258, 258);
    dnoxLcd.setBounds (82, 372, 158, 30);
    voiceBtn.setBounds (300, 144, 74, 32);
    musicBtn.setBounds (300, 179, 74, 32);
    naturalBtn.setBounds (300, 232, 74, 32);
    focusBtn.setBounds (300, 267, 74, 32);
    hissBtn.setBounds (300, 318, 74, 24);
    clickBtn.setBounds (300, 344, 74, 24);
    humBtn.setBounds (300, 370, 74, 24);

    vuIn.setBounds (408, 124, 226, 104);
    vuOut.setBounds (408, 234, 226, 104);
    reductionBar.setBounds (408, 362, 226, 34);

    scope.setBounds (668, 124, 306, 214);
    listenOutBtn.setBounds (744, 346, 110, 50);
    listenNoiseBtn.setBounds (862, 346, 110, 50);

    broadBtn.setBounds (28, 474, 108, 52);
    multiBtn.setBounds (28, 534, 108, 52);

    int x = 150;
    for (int i = 0; i < 5; ++i)
    {
        bandKnobs[i]->setBounds (x, 474, 78, 128);
        x += 78;
        if (i < 4)
        {
            xoverKnobs[i]->setBounds (x, 506, 52, 96);
            x += 52;
        }
    }

    terminal.setBounds (780, 454, 194, 140);
}

void AlphaDnoxEditor::resized()
{
    const float s = (float) getWidth() / (float) kBaseWidth;
    content.setTransform (AffineTransform::scale (s));
}

bool AlphaDnoxEditor::isInterestedInFileDrag (const StringArray& files)
{
    return fileBar != nullptr && files.size() == 1;
}

void AlphaDnoxEditor::filesDropped (const StringArray& files, int, int)
{
    if (fileBar != nullptr && files.size() > 0)
        fileBar->openFile (File (files[0]));
}

void AlphaDnoxEditor::setChoice (const char* id, int index)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) index));
        prm->endChangeGesture();
    }
}

void AlphaDnoxEditor::stepPreset (int delta)
{
    const int n = proc.getNumPrograms();
    proc.setCurrentProgram ((proc.getCurrentProgram() + delta + n) % n);
    proc.updateHostDisplay (AudioProcessor::ChangeDetails().withProgramChanged (true));
}

void AlphaDnoxEditor::showPresetMenu()
{
    PopupMenu m;
    m.setLookAndFeel (&lnf);
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        m.addItem (i + 1, proc.getProgramName (i), true, i == proc.getCurrentProgram());
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetLcd), [this] (int r) {
        if (r > 0)
        {
            proc.setCurrentProgram (r - 1);
            proc.updateHostDisplay (AudioProcessor::ChangeDetails().withProgramChanged (true));
        }
    });
}

void AlphaDnoxEditor::mouseDown (const MouseEvent& e)
{
    if (e.eventComponent == &presetLcd)
        showPresetMenu();
}

void AlphaDnoxEditor::timerCallback()
{
    using namespace dnox::params;
    auto& ap = proc.apvts;
    const int modeIdx = roundToInt (ap.getRawParameterValue (mode)->load());
    const int charIdx = roundToInt (ap.getRawParameterValue (character)->load());
    const int listenIdx = roundToInt (ap.getRawParameterValue (listen)->load());
    const float amountPct = ap.getRawParameterValue (amount)->load();
    const bool musicMode = ap.getRawParameterValue (source)->load() > 0.5f;
    if (content.musicMode != musicMode)
    {
        content.musicMode = musicMode;
        content.repaint();
    }
    voiceBtn.setToggleState (! musicMode, dontSendNotification);
    musicBtn.setToggleState (musicMode, dontSendNotification);
    naturalBtn.setButtonText (musicMode ? "GENTLE" : "NATURAL");
    focusBtn.setButtonText (musicMode ? "STRONG" : "FOCUS");
    for (auto* b : { &hissBtn, &clickBtn, &humBtn })
    {
        b->setEnabled (musicMode);
        b->setAlpha (musicMode ? 1.0f : 0.35f);
    }

    broadBtn.setToggleState (modeIdx == 0, dontSendNotification);
    multiBtn.setToggleState (modeIdx == 1, dontSendNotification);
    naturalBtn.setToggleState (charIdx == 0, dontSendNotification);
    focusBtn.setToggleState (charIdx == 1, dontSendNotification);
    listenOutBtn.setToggleState (listenIdx == 0, dontSendNotification);
    listenNoiseBtn.setToggleState (listenIdx == 1, dontSendNotification);
    scope.setNoiseMode (listenIdx == 1);

    for (auto& k : bandKnobs)
    {
        k->setEnabled (modeIdx == 1);
        k->setAlpha (modeIdx == 1 ? 1.0f : 0.45f);
    }
    for (auto& k : xoverKnobs)
    {
        k->setEnabled (modeIdx == 1);
        k->setAlpha (modeIdx == 1 ? 1.0f : 0.45f);
    }

    // D-NOX read-out
    {
        const float db = dnox::amountToReductionDb (amountPct * 0.01f);
        String t = String (roundToInt (amountPct)) + "% ";
        t << (db >= 999.0f ? "MAX" : (db <= 0.0f ? "OFF" : "-" + String (roundToInt (db)) + "dB"));
        dnoxLcd.setText (t, "888% -88dB");
    }

    if (fileBar != nullptr)
        fileBar->refresh();

    presetLcd.setText (String (proc.getCurrentProgram() + 1).paddedLeft ('0', 2) + "  " + proc.getProgramName (proc.getCurrentProgram()));

    // meters
    auto& m = proc.meters;
    vuIn.setLevel (m.inRms.load(), m.inPeak.load());
    vuOut.setLevel (m.outRms.load(), m.outPeak.load());
    {
        const float in = m.inRms.load(), out = m.outRms.load();
        float red = 0.0f;
        if (in > 1e-4f && listenIdx == 0)
            red = jlimit (0.0f, 30.0f, Decibels::gainToDecibels (in / jmax (out, 1e-6f)));
        reductionSmoothed += (red - reductionSmoothed) * (red > reductionSmoothed ? 0.35f : 0.12f);
        reductionBar.setValue (reductionSmoothed);
    }

    // scope history
    {
        constexpr int show = 300;
        float o[show], rm[show];
        const int w = proc.histWrite.load (std::memory_order_acquire);
        for (int i = 0; i < show; ++i)
        {
            const int idx = (w - show + i + AlphaDnoxProcessor::kHistorySize) % AlphaDnoxProcessor::kHistorySize;
            o[i] = proc.histOut[(size_t) idx].load (std::memory_order_relaxed);
            rm[i] = proc.histRemoved[(size_t) idx].load (std::memory_order_relaxed);
        }
        scope.setData (o, rm, show);
    }

    // engine status
    const auto st = proc.getEngineState();
    ++blink;
    String stateTxt;
    if (musicMode)
        stateTxt = "RESTORE DSP";
    else if (st == AlphaDnoxProcessor::EngineState::loading)
        stateTxt = (blink / 8) % 2 ? "LOADING..." : "LOADING";
    else if (st == AlphaDnoxProcessor::EngineState::failed)
        stateTxt = "ERROR (PASS-THRU)";
    else
        stateTxt = m.neuralActive.load() ? "NEURAL LIVE" : "NEURAL READY";

    if (blink % 8 != 1)
        return;  // the status terminal only needs ~4 updates per second

    const double sr = proc.getCurrentSampleRate();
    const double latMs = 1000.0 * proc.getCurrentLatency() / jmax (1.0, sr);
    StringArray lines;
    lines.add ("> ALPHA D-NOX v" + String (JucePlugin_VersionString));
    lines.add ("CORE : " + stateTxt);
    lines.add (musicMode ? "MODE : MUSIC RESTORE" : "MODEL: DEEPFILTERNET3");
    lines.add ("RATE : " + String (sr / 1000.0, 1) + " kHz");
    lines.add ("LAT  : " + String (latMs, 1) + " ms" + (m.recoveries.load() > 0 ? "  FIX " + String (m.recoveries.load()) : String()));
    if (musicMode)
        lines.add ("CLICKS " + String (m.clicks.load()) + "  HUM " + String (m.humHz.load()) + "Hz");
    else
        lines.add ("LSNR : " + String (m.lsnr.load(), 1) + " dB");
    lines.add (String (modeIdx == 0 ? "BROADBAND" : "MULTIBAND") + "/" + (charIdx == 0 ? (musicMode ? "GENTLE" : "NATURAL") : (musicMode ? "STRONG" : "FOCUS"))
               + ((blink / 10) % 2 ? "_" : " "));
    terminal.setLines (lines);
}
