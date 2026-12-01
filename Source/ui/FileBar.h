// Alpha D-NOX stand-alone app - file bar (open / play / FILE-LIVE / export).
#pragma once

#include "PluginProcessor.h"
#include "ui/DnoxLookAndFeel.h"

namespace dnox::ui
{

class FileBar final : public juce::Component
{
public:
    explicit FileBar (AlphaDnoxProcessor& p);
    ~FileBar() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    /** call from the editor timer */
    void refresh();
    void openFile (const juce::File& f);

private:
    void chooseFile();
    void startExport();
    void setStatus (const juce::String& s, bool error = false);
    void setSource (bool live);

    AlphaDnoxProcessor& proc;
    dnox::app::AppSession& session;
    juce::TextButton openBtn { "OPEN" }, playBtn, fileBtn { "FILE" }, liveBtn { "LIVE" }, exportBtn { "EXPORT" };
    juce::Rectangle<int> timeline;
    juce::String status, lastSignature;
    bool statusIsError = false;
    juce::uint32 statusTime = 0;
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace dnox::ui
