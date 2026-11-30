// Alpha D-NOX stand-alone app - file player (FILE/LIVE input) and offline export.
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>

#include "dsp/DnoxEngine.h"

#include <atomic>
#include <functional>
#include <memory>

namespace dnox::app
{

class AppSession
{
public:
    using NeuralFactory = std::function<std::unique_ptr<dnox::NeuralSet> (int channels)>;
    enum class Source { file, live };

    AppSession();
    ~AppSession();

    // ---------------------------------------------------------------- audio thread
    void prepare (double sampleRate, int blockSize);
    void release();
    /** FILE mode: replaces the buffer with the file playback and returns true.
        LIVE mode: returns false (the device input is used). */
    bool renderInput (juce::AudioBuffer<float>& buffer);

    // ---------------------------------------------------------------- message thread
    void setSource (Source s);
    Source getSource() const noexcept { return source.load(); }

    /** Opens an audio or video file (video needs ffmpeg). `done` runs on the message thread. */
    void open (const juce::File& f, std::function<void (bool ok, juce::String message)> done);
    bool hasFile() const noexcept { return loaded.load(); }
    bool isBusy() const noexcept { return busy.load(); }
    juce::File getOriginalFile() const { return original; }
    bool isVideo() const noexcept { return video; }
    juce::String getDisplayName() const;

    void play();
    void stop();
    bool isPlaying() const;
    void seekFraction (double f);
    double getPositionSeconds() const;
    double getLengthSeconds() const;
    /** call from a timer: rewinds when the end is reached */
    void update();

    /** Suggested output file for an export. */
    juce::File suggestedExportFile() const;
    /** Renders the whole file with `params` to `out` on a background thread. */
    bool startExport (const juce::File& out, const dnox::EngineParams& params, NeuralFactory factory,
                      std::function<void (bool ok, juce::String message)> done);
    bool isExporting() const noexcept { return exporting.load(); }
    float getExportProgress() const noexcept { return exportProgress.load(); }
    void cancelExport() noexcept { cancel.store (true); }

    juce::AudioFormatManager& getFormats() { return formats; }
    juce::String getAudioWildcard() const;

private:
    bool renderOffline (const juce::File& in, const juce::File& out, bool floatOut, const dnox::EngineParams& p,
                        NeuralFactory& factory, juce::String& error);

    juce::AudioFormatManager formats;
    juce::TimeSliceThread readAhead { "Alpha D-NOX file reader" };
    juce::AudioTransportSource transport;
    std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
    juce::ThreadPool pool { 1 };

    std::atomic<Source> source { Source::file };
    std::atomic<bool> loaded { false }, busy { false }, exporting { false }, cancel { false };
    std::atomic<float> exportProgress { 0.0f };
    juce::File original, decoded, tempDir;
    bool video = false;
    double fileRate = 44100.0;
    double deviceRate = 44100.0;
    int deviceBlock = 512;
    bool prepared = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

} // namespace dnox::app
