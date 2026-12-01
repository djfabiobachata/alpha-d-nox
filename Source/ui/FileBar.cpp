// Alpha D-NOX stand-alone app - file bar.
#include "FileBar.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_utils/juce_audio_utils.h>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace dnox::ui
{
using namespace juce;

namespace
{
void setDeviceInputMuted (bool muted)
{
   #if JucePlugin_Build_Standalone
    if (auto* holder = StandalonePluginHolder::getInstance())
        holder->getMuteInputValue().setValue (muted);
   #else
    ignoreUnused (muted);
   #endif
}

String formatTime (double s)
{
    if (! (s >= 0.0)) s = 0.0;
    const int t = (int) s;
    return String (t / 60).paddedLeft ('0', 2) + ":" + String (t % 60).paddedLeft ('0', 2);
}
} // namespace

FileBar::FileBar (AlphaDnoxProcessor& p) : proc (p), session (*p.getSession())
{
    for (auto* b : { &openBtn, &exportBtn })
        addAndMakeVisible (b);
    for (auto* b : { &fileBtn, &liveBtn })
    {
        b->getProperties().set ("kind", "lamp");
        addAndMakeVisible (b);
    }
    playBtn.getProperties().set ("kind", "play");
    addAndMakeVisible (playBtn);

    openBtn.setTooltip ("Open an audio or video file (or drag it onto the window)");
    playBtn.setTooltip ("Play / stop the file through Alpha D-NOX");
    fileBtn.setTooltip ("Process the opened file");
    liveBtn.setTooltip ("Process the audio interface input live (microphone). Use headphones!");
    exportBtn.setTooltip ("Export the whole file with the current settings");

    openBtn.onClick = [this] { chooseFile(); };
    playBtn.onClick = [this] {
        if (session.isPlaying()) session.stop();
        else { setSource (false); session.play(); }
    };
    fileBtn.onClick = [this] { setSource (false); };
    liveBtn.onClick = [this] { setSource (true); };
    exportBtn.onClick = [this] {
        if (session.isExporting()) session.cancelExport();
        else startExport();
    };

    // FILE mode replaces the input, so the device input never needs muting (no feedback)
    setDeviceInputMuted (false);
    setStatus ("Apri o trascina un file audio/video  -  Open or drop an audio/video file");
}

FileBar::~FileBar() = default;

void FileBar::setStatus (const String& s, bool error)
{
    status = s;
    statusIsError = error;
    statusTime = Time::getMillisecondCounter();
    repaint();
}

void FileBar::setSource (bool live)
{
    session.setSource (live ? dnox::app::AppSession::Source::live : dnox::app::AppSession::Source::file);
    setDeviceInputMuted (false);
    if (live)
        setStatus ("LIVE: ingresso della scheda audio  -  use headphones to avoid feedback");
    refresh();
}

void FileBar::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    openBtn.setBounds (r.removeFromLeft (74));
    r.removeFromLeft (8);
    playBtn.setBounds (r.removeFromLeft (46));
    r.removeFromLeft (10);
    exportBtn.setBounds (r.removeFromRight (150));
    r.removeFromRight (12);
    liveBtn.setBounds (r.removeFromRight (64));
    r.removeFromRight (4);
    fileBtn.setBounds (r.removeFromRight (64));
    r.removeFromRight (12);
    timeline = r.expanded (0, 2);
}

void FileBar::paint (Graphics& g)
{
    DnoxLookAndFeel::drawPanel (g, getLocalBounds().toFloat(), {});

    auto tl = timeline.toFloat();
    DnoxLookAndFeel::drawRecess (g, tl, 4.0f);
    auto inner = tl.reduced (10.0f, 5.0f);

    // progress / position bar
    auto bar = inner.removeFromBottom (5.0f);
    g.setColour (colours::lcdGhost);
    g.fillRoundedRectangle (bar, 2.0f);
    if (session.isExporting())
    {
        g.setGradientFill (ColourGradient (colours::violet, bar.getX(), 0, colours::magenta, bar.getRight(), 0, false));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * session.getExportProgress()), 2.0f);
    }
    else if (session.hasFile() && session.getLengthSeconds() > 0)
    {
        const float f = (float) (session.getPositionSeconds() / session.getLengthSeconds());
        g.setGradientFill (ColourGradient (colours::violet, bar.getX(), 0, colours::cyan, bar.getRight(), 0, false));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * jlimit (0.0f, 1.0f, f)), 2.0f);
        g.setColour (colours::text);
        g.fillEllipse (Rectangle<float> (7, 7).withCentre ({ bar.getX() + bar.getWidth() * f, bar.getCentreY() }));
    }
    inner.removeFromBottom (2.0f);

    // line 1: file name + time      line 2: status
    auto line1 = inner.removeFromTop (inner.getHeight() * 0.55f);
    String name = session.hasFile() ? session.getDisplayName() : String ("NO FILE");
    if (session.isVideo()) name = "[VIDEO] " + name;
    String timeTxt;
    if (session.getSource() == dnox::app::AppSession::Source::live)
        timeTxt = "LIVE INPUT";
    else if (session.hasFile())
        timeTxt = formatTime (session.getPositionSeconds()) + " / " + formatTime (session.getLengthSeconds());
    auto timeArea = line1.removeFromRight (150.0f);
    DnoxLookAndFeel::drawGlowText (g, name, line1, Fonts::mono (15.0f), colours::cyan, Justification::centredLeft, 0.5f);
    DnoxLookAndFeel::drawGlowText (g, timeTxt, timeArea, Fonts::mono (15.0f), colours::cyan, Justification::centredRight, 0.5f);

    String st = status;
    if (session.isExporting())
        st = "EXPORT " + String (roundToInt (session.getExportProgress() * 100.0f)) + "%  -  " + st;
    else if (session.isBusy())
        st = "LOADING...";
    DnoxLookAndFeel::drawGlowText (g, st, inner, Fonts::mono (12.0f),
                                   statusIsError ? colours::magenta : colours::cyan.withAlpha (0.7f),
                                   Justification::centredLeft, 0.0f);
}

void FileBar::mouseDown (const MouseEvent& e)
{
    if (timeline.contains (e.getPosition()) && session.hasFile() && ! session.isExporting())
        session.seekFraction ((double) (e.x - timeline.getX() - 10) / (double) jmax (1, timeline.getWidth() - 20));
}

void FileBar::mouseDrag (const MouseEvent& e) { mouseDown (e); }

void FileBar::refresh()
{
    session.update();
    const bool live = session.getSource() == dnox::app::AppSession::Source::live;
    fileBtn.setToggleState (! live, dontSendNotification);
    liveBtn.setToggleState (live, dontSendNotification);
    playBtn.setToggleState (session.isPlaying(), dontSendNotification);
    playBtn.setEnabled (session.hasFile() && ! session.isExporting());
    exportBtn.setButtonText (session.isExporting() ? "CANCEL" : "EXPORT");
    exportBtn.setEnabled (session.hasFile() && ! session.isBusy());
    openBtn.setEnabled (! session.isExporting() && ! session.isBusy());

    // repaint only when something visible changed
    const String sig = String ((int) session.hasFile()) + String ((int) live) + String ((int) session.isBusy())
                       + String ((int) (session.getPositionSeconds() * 10.0)) + "/"
                       + String ((int) (session.getExportProgress() * 200.0f)) + String ((int) session.isExporting()) + status;
    if (sig != lastSignature)
    {
        lastSignature = sig;
        repaint();
    }
}

void FileBar::chooseFile()
{
    chooser = std::make_unique<FileChooser> ("Open audio or video", File::getSpecialLocation (File::userMusicDirectory),
                                             session.getAudioWildcard());
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [this] (const FileChooser& fc) {
                              const auto f = fc.getResult();
                              if (f.existsAsFile())
                                  openFile (f);
                          });
}

void FileBar::openFile (const File& f)
{
    session.stop();
    setStatus ("Loading " + f.getFileName() + "...");
    Component::SafePointer<FileBar> safe (this);
    session.open (f, [safe] (bool ok, String msg) {
        if (safe == nullptr) return;
        safe->setSource (false);
        if (ok)
            safe->setStatus ("Premi PLAY per ascoltare, EXPORT per salvare  -  PLAY to listen, EXPORT to save");
        else
            safe->setStatus (msg, true);
    });
}

void FileBar::startExport()
{
    const auto suggestion = session.suggestedExportFile();
    const String pattern = session.isVideo() ? "*" + session.getOriginalFile().getFileExtension() : "*.wav;*.flac;*.aif;*.aiff";
    chooser = std::make_unique<FileChooser> ("Export cleaned file", suggestion, pattern);
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles
                              | FileBrowserComponent::warnAboutOverwriting,
                          [this] (const FileChooser& fc) {
                              auto out = fc.getResult();
                              if (out == File())
                                  return;
                              if (out == session.getOriginalFile())
                              {
                                  setStatus ("Scegli un file diverso dall'originale  -  choose a different file", true);
                                  return;
                              }
                              if (! session.isVideo() && ! out.hasFileExtension ("wav;flac;aif;aiff"))
                                  out = out.withFileExtension ("wav");
                              session.stop();
                              Component::SafePointer<FileBar> safe (this);
                              const bool started = session.startExport (
                                  out, proc.makeEngineParams(),
                                  [p = &proc] (int ch) { return p->createOfflineNeuralSet (ch); },
                                  [safe] (bool ok, String msg) {
                                      if (safe == nullptr) return;
                                      if (ok)
                                          safe->setStatus ("Esportato / Exported: " + msg);
                                      else
                                          safe->setStatus (msg, true);
                                  });
                              setStatus (started ? "Exporting to " + out.getFileName() : "cannot start the export", ! started);
                          });
}

} // namespace dnox::ui
