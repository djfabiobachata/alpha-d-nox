// Alpha D-NOX stand-alone app - file player and offline export.
#include "AppSession.h"
#include "FfmpegTools.h"

namespace dnox::app
{
using namespace juce;

AppSession::AppSession()
{
    formats.registerBasicFormats();
    readAhead.startThread (Thread::Priority::normal);
    tempDir = File::getSpecialLocation (File::tempDirectory)
                  .getChildFile ("AlphaDNOX-" + String::toHexString (Random::getSystemRandom().nextInt64()));
    tempDir.createDirectory();
}

AppSession::~AppSession()
{
    cancel.store (true);
    *alive = false;
    pool.removeAllJobs (true, 60000);
    transport.setSource (nullptr);
    readerSource.reset();
    readAhead.stopThread (2000);
    tempDir.deleteRecursively();
}

//==============================================================================
void AppSession::prepare (double sampleRate, int blockSize)
{
    deviceRate = sampleRate;
    deviceBlock = blockSize;
    transport.prepareToPlay (blockSize, sampleRate);
    prepared = true;
}

void AppSession::release()
{
    transport.releaseResources();
    prepared = false;
}

bool AppSession::renderInput (AudioBuffer<float>& buffer)
{
    if (source.load() == Source::live)
        return false;
    buffer.clear();
    if (loaded.load())
    {
        AudioSourceChannelInfo info (&buffer, 0, buffer.getNumSamples());
        transport.getNextAudioBlock (info);
    }
    return true;
}

//==============================================================================
void AppSession::setSource (Source s)
{
    source.store (s);
    if (s == Source::live)
        transport.stop();
}

String AppSession::getDisplayName() const
{
    return original.getFileName();
}

String AppSession::getAudioWildcard() const
{
    return formats.getWildcardForAllFormats() + ";*.mp4;*.mov;*.m4v;*.mkv;*.avi;*.webm;*.mts;*.mxf;*.mpg;*.wmv";
}

void AppSession::open (const File& f, std::function<void (bool, String)> done)
{
    if (busy.load() || exporting.load())
    {
        done (false, "busy, please wait");
        return;
    }
    busy.store (true);
    std::weak_ptr<bool> guard = alive;

    pool.addJob ([this, f, done, guard]
    {
        String error;
        File decodedFile = f;
        bool isVid = isVideoFile (f);

        // files JUCE cannot decode (video, some codecs) go through ffmpeg
        std::unique_ptr<AudioFormatReader> probe (isVid ? nullptr : formats.createReaderFor (f));
        if (probe == nullptr)
        {
            const auto ffmpeg = findFfmpeg();
            if (! ffmpeg.existsAsFile())
                error = isVid ? "Per i video serve ffmpeg / Video needs ffmpeg (ffmpeg.org, brew install ffmpeg)"
                              : "Formato non supportato / Unsupported format";
            else
            {
                decodedFile = tempDir.getChildFile ("source-" + String (Time::currentTimeMillis()) + ".wav");
                if (! extractAudio (ffmpeg, f, decodedFile, error))
                    decodedFile = File();
            }
        }
        probe.reset();

        MessageManager::callAsync ([this, f, decodedFile, isVid, error, done, guard]
        {
            if (guard.expired() || ! *guard.lock())
                return;
            busy.store (false);
            if (error.isNotEmpty() || ! decodedFile.existsAsFile())
            {
                done (false, error.isNotEmpty() ? error : "cannot open file");
                return;
            }
            std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (decodedFile));
            if (reader == nullptr)
            {
                done (false, "cannot read audio");
                return;
            }
            const double rate = reader->sampleRate;
            auto newSource = std::make_unique<AudioFormatReaderSource> (reader.release(), true);
            transport.stop();
            transport.setSource (nullptr);
            readerSource = std::move (newSource);
            transport.setSource (readerSource.get(), 65536, &readAhead, rate, 2);
            if (decoded.existsAsFile() && decoded.isAChildOf (tempDir))
                decoded.deleteFile();
            original = f;
            decoded = decodedFile;
            video = isVid;
            fileRate = rate;
            loaded.store (true);
            source.store (Source::file);
            done (true, f.getFileName());
        });
    });
}

void AppSession::play()
{
    if (! loaded.load())
        return;
    if (transport.hasStreamFinished())
        transport.setPosition (0.0);
    transport.start();
}

void AppSession::stop() { transport.stop(); }
bool AppSession::isPlaying() const { return transport.isPlaying(); }

void AppSession::seekFraction (double f)
{
    if (loaded.load())
        transport.setPosition (jlimit (0.0, 1.0, f) * transport.getLengthInSeconds());
}

double AppSession::getPositionSeconds() const { return transport.getCurrentPosition(); }
double AppSession::getLengthSeconds() const { return transport.getLengthInSeconds(); }

void AppSession::update()
{
    if (loaded.load() && transport.hasStreamFinished() && ! transport.isPlaying())
        transport.setPosition (0.0);
}

File AppSession::suggestedExportFile() const
{
    if (! loaded.load())
        return {};
    String ext = original.getFileExtension();
    if (! video && ! original.hasFileExtension ("wav;flac;aif;aiff"))
        ext = ".wav";
    return original.getSiblingFile (original.getFileNameWithoutExtension() + "_dnox" + ext);
}

//==============================================================================
bool AppSession::startExport (const File& out, const dnox::EngineParams& params, NeuralFactory factory,
                              std::function<void (bool, String)> done)
{
    if (! loaded.load() || exporting.load() || busy.load())
        return false;
    exporting.store (true);
    cancel.store (false);
    exportProgress.store (0.0f);
    std::weak_ptr<bool> guard = alive;
    const File in = decoded, orig = original;
    const bool isVid = video;

    pool.addJob ([this, out, params, factory, done, guard, in, orig, isVid]() mutable
    {
        String error;
        bool ok = false;
        if (isVid)
        {
            const auto ffmpeg = findFfmpeg();
            const auto tmp = tempDir.getChildFile ("export-" + String (Time::currentTimeMillis()) + ".wav");
            ok = renderOffline (in, tmp, true, params, factory, error)
                 && (ffmpeg.existsAsFile() || (error = "ffmpeg not found", false))
                 && remuxWithAudio (ffmpeg, orig, tmp, out, error);
            tmp.deleteFile();
        }
        else
        {
            ok = renderOffline (in, out, false, params, factory, error);
        }
        if (! ok)
            out.deleteFile();
        if (cancel.load())
            error = "export cancelled";

        MessageManager::callAsync ([this, ok, error, out, done, guard]
        {
            if (guard.expired() || ! *guard.lock())
                return;
            exporting.store (false);
            done (ok && error.isEmpty(), ok && error.isEmpty() ? out.getFullPathName() : error);
        });
    });
    return true;
}

bool AppSession::renderOffline (const File& in, const File& out, bool floatOut, const dnox::EngineParams& p,
                                NeuralFactory& factory, String& error)
{
    std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (in));
    if (reader == nullptr) { error = "cannot read " + in.getFileName(); return false; }

    const int ch = (int) reader->numChannels;
    const int64 N = reader->lengthInSamples;
    const double fs = reader->sampleRate;
    if (ch <= 0 || N <= 0 || fs < 8000.0) { error = "empty or invalid audio"; return false; }

    // output writer
    std::unique_ptr<AudioFormat> fmt;
    int bits = 24;
    if (floatOut) { fmt = std::make_unique<WavAudioFormat>(); bits = 32; }
    else if (out.hasFileExtension ("flac")) fmt = std::make_unique<FlacAudioFormat>();
    else if (out.hasFileExtension ("aif;aiff")) fmt = std::make_unique<AiffAudioFormat>();
    else fmt = std::make_unique<WavAudioFormat>();

    out.deleteFile();
    std::unique_ptr<OutputStream> stream = out.createOutputStream();
    if (stream == nullptr) { error = "cannot write " + out.getFullPathName(); return false; }
    const auto options = AudioFormatWriterOptions{}
                             .withSampleRate (fs)
                             .withNumChannels (ch)
                             .withBitsPerSample (bits)
                             .withSampleFormat (floatOut ? AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                         : AudioFormatWriterOptions::SampleFormat::integral);
    std::unique_ptr<AudioFormatWriter> writer = fmt->createWriterFor (stream, options);
    if (writer == nullptr) { error = "cannot create the output file"; return false; }

    // one engine per channel pair
    constexpr int kBlock = 4096;
    const int groups = (ch + 1) / 2;
    std::vector<std::unique_ptr<dnox::DnoxEngine>> engines;
    std::vector<std::unique_ptr<dnox::NeuralSet>> sets;
    for (int g = 0; g < groups; ++g)
    {
        const int nch = jmin (2, ch - g * 2);
        auto e = std::make_unique<dnox::DnoxEngine>();
        e->prepare (fs, kBlock, nch);
        engines.push_back (std::move (e));
        sets.push_back (p.music ? nullptr : factory (nch));
        if (! p.music && sets.back() == nullptr) { error = "neural engine not available"; return false; }
    }
    const int64 L = engines[0]->getLatencySamples();

    // stream = mirrored pre-roll + signal + mirrored tail (same as the CLI)
    const int64 P = jmin<int64> ((int64) (fs * 2.0), N > 1 ? N - 1 : 0);
    const int64 T = L + 16;
    const int64 S = P + N + T;
    AudioBuffer<float> head (ch, (int) P + 1), tail (ch, (int) jmin<int64> (N, T + 2));
    reader->read (&head, 0, head.getNumSamples(), 0, true, true);
    reader->read (&tail, 0, tail.getNumSamples(), N - tail.getNumSamples(), true, true);
    const int64 tailStart = N - tail.getNumSamples();

    AudioBuffer<float> main (ch, kBlock), block (ch, kBlock), outBlock (ch, kBlock);
    int64 written = 0;

    for (int64 pos = 0; pos < S; pos += kBlock)
    {
        if (cancel.load()) { error = "export cancelled"; return false; }
        const int n = (int) jmin<int64> (kBlock, S - pos);

        // main-region samples in this block
        const int64 a = jlimit<int64> (0, N, pos - P), b = jlimit<int64> (0, N, pos + n - P);
        if (b > a)
            reader->read (&main, 0, (int) (b - a), a, true, true);

        for (int c = 0; c < ch; ++c)
        {
            float* dst = block.getWritePointer (c);
            const float* hd = head.getReadPointer (c);
            const float* tl = tail.getReadPointer (c);
            const float* mn = main.getReadPointer (c);
            for (int i = 0; i < n; ++i)
            {
                const int64 k = pos + i;
                if (k < P) dst[i] = hd[P - k];
                else if (k < P + N) dst[i] = mn[k - P - a];
                else
                {
                    const int64 m = N - 2 - (k - P - N);  // x[N-2], x[N-3], ...
                    dst[i] = (m >= tailStart && m >= 0) ? tl[m - tailStart] : 0.0f;
                }
            }
        }

        for (int g = 0; g < groups; ++g)
        {
            const int c0 = g * 2, nch = jmin (2, ch - c0);
            float* ptrs[2] = { block.getWritePointer (c0), nch > 1 ? block.getWritePointer (c0 + 1) : nullptr };
            engines[(size_t) g]->process (ptrs, nch, n, p, sets[(size_t) g].get());
        }

        // output stream index k -> signal index k - L - P
        const int64 first = jmax<int64> (pos, L + P), last = jmin<int64> (pos + n, L + P + N);
        if (last > first)
        {
            const int cnt = (int) (last - first);
            for (int c = 0; c < ch; ++c)
                outBlock.copyFrom (c, 0, block, c, (int) (first - pos), cnt);
            if (! writer->writeFromAudioSampleBuffer (outBlock, 0, cnt))
            {
                error = "write error (disk full?)";
                return false;
            }
            written += cnt;
        }
        exportProgress.store ((float) ((double) (pos + n) / (double) S));
    }
    writer.reset();
    exportProgress.store (1.0f);
    return written == N;
}

} // namespace dnox::app
