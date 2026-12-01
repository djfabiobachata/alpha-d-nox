// Alpha D-NOX - real-time engine implementation.
#include "DnoxEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dnox
{

namespace
{
constexpr int kWarmupFrames = 4;    // neural frames passed through after (re)start
constexpr double kXoverTau = 0.05;  // crossover frequency smoothing (s)

inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }

/** true if every sample is finite and within +-kMaxSample */
inline bool frameValid (const float* x, int n) noexcept
{
    for (int i = 0; i < n; ++i)
        if (! (std::abs (x[i]) <= kMaxSample))  // also false for NaN
            return false;
    return true;
}

inline float sanitize (float v) noexcept
{
    if (! (std::abs (v) <= kMaxSample))
        return std::isnan (v) ? 0.0f : (v > 0.0f ? kMaxSample : -kMaxSample);
    return v;
}
} // namespace

float amountToReductionDb (float amount) noexcept
{
    if (amount <= 0.0005f)
        return 0.0f;
    if (amount >= 0.995f)
        return 999.0f;
    return 60.0f * std::pow (amount, 1.4f);
}

float amountToRemoveFactor (float amount) noexcept
{
    const float db = amountToReductionDb (amount);
    if (db <= 0.0f)
        return 0.0f;
    if (db >= 999.0f)
        return 1.0f;
    return 1.0f - std::pow (10.0f, -db / 20.0f);
}

struct DnoxEngine::Channel
{
    Resampler up, down;
    std::array<float, kNeuralFrame> frameIn {}, frameOut {}, frameFb {};
    int frameFill = 0;
    int staggerIn = 0;                              // zeros pre-filled at the input (frame phase)
    std::array<float, kNeuralFrame> post {};        // output delay that equalises the stagger
    int postPos = 0, postLen = kNeuralFrame;

    std::array<float, kNeuralLatency> fbDelay {};  // pass-through path while the network warms up
    int fbPos = 0;

    std::vector<float> fifo;  // processed signal at host rate
    int64_t fifoMask = 0, wr = 0, rd = 0;

    std::vector<float> dryLine;  // latency-compensated dry signal
    int dryPos = 0;

    Crossover5 xo;

    NeuralChannel* boundNN = nullptr;
    int64_t nnFrames = 0;
    bool nnFailed = false;
    bool focusSent = false;
    float lastLsnr = 0.0f;
    bool lastFrameNeural = false;

    MusicRestorer restorer;
    std::array<float, kNeuralFrame> frameMusic {};
    bool lastMusic = false;

    inline void fifoPush (float v) noexcept
    {
        fifo[(size_t) (wr & fifoMask)] = v;
        ++wr;
    }
};

DnoxEngine::DnoxEngine() = default;
DnoxEngine::~DnoxEngine() = default;

void DnoxEngine::prepare (double sampleRate, int maximumBlockSize, int numChannels)
{
    fs = sampleRate > 0 ? sampleRate : 48000.0;
    fsInt = (int) std::llround (fs);
    needsResampling = fsInt != kNeuralRate;
    maxBlock = std::max (1, maximumBlockSize);
    numCh = std::clamp (numChannels, 1, kMaxChannels);

    double hold = 0.0;
    chans.clear();
    for (int ch = 0; ch < kMaxChannels; ++ch)
    {
        auto c = std::make_unique<Channel>();
        if (needsResampling)
        {
            c->up.prepare (fsInt, kNeuralRate);
            c->down.prepare (kNeuralRate, fsInt);
            hold = c->up.holdbackSeconds() + c->down.holdbackSeconds();
        }
        c->staggerIn = (ch * kNeuralFrame) / kMaxChannels;  // L: 0, R: 240
        c->postLen = kNeuralFrame - c->staggerIn;          // L: 480, R: 240 -> same total delay
        chans.push_back (std::move (c));
    }

    if (needsResampling)
        prefill = (int) std::ceil ((hold + (double) kNeuralFrame / (double) kNeuralRate) * fs) + 4;
    else
        prefill = kNeuralFrame;

    const int neuralDelayHost = (int) std::llround ((double) kNeuralPathDelay * fs / (double) kNeuralRate);
    dryDelay = prefill + neuralDelayHost;
    latency = dryDelay;

    int cap = 1;
    while (cap < 4 * (prefill + maxBlock) + 8192)
        cap <<= 1;

    for (auto& c : chans)
    {
        c->fifo.assign ((size_t) cap, 0.0f);
        c->fifoMask = cap - 1;
        c->dryLine.assign ((size_t) dryDelay, 0.0f);
        c->xo.prepare (fs);
        c->xo.setFrequencies (xoverCur.data());
    }

    tmpDry.assign ((size_t) maxBlock, 0.0f);
    tmpProc.assign ((size_t) maxBlock, 0.0f);
    scopeOut.assign ((size_t) maxBlock, 0.0f);
    scopeRemoved.assign ((size_t) maxBlock, 0.0f);
    reset();
}

void DnoxEngine::reset()
{
    for (auto& c : chans)
    {
        c->up.reset();
        c->down.reset();
        c->frameIn.fill (0.0f);
        c->frameFill = c->staggerIn;
        c->post.fill (0.0f);
        c->postPos = 0;
        c->fbDelay.fill (0.0f);
        c->fbPos = 0;
        std::fill (c->fifo.begin(), c->fifo.end(), 0.0f);
        c->rd = 0;
        c->wr = prefill;  // prefilled with silence = constant latency
        std::fill (c->dryLine.begin(), c->dryLine.end(), 0.0f);
        c->dryPos = 0;
        c->xo.reset();
        c->nnFrames = 0;  // re-run the warm-up (network still holds old audio)
        c->restorer.reset();
        c->lastMusic = music;
    }
    stats = {};
    firstBlock = true;
}

void DnoxEngine::updateTargets (const EngineParams& p)
{
    const float a = std::clamp (p.amount, 0.0f, 1.0f);
    broadGainTgt = amountToRemoveFactor (a);
    for (size_t b = 0; b < 5; ++b)
        bandGainTgt[b] = amountToRemoveFactor (a * std::clamp (p.bandAmount[b], 0.0f, 1.0f));
    mbMixTgt = p.multiband ? 1.0f : 0.0f;
    noiseMixTgt = p.noiseOnly ? 1.0f : 0.0f;
    outGainTgt = std::max (0.0f, p.outputGain);
    bypassTgt = p.bypass ? 1.0f : 0.0f;
    focus = p.focus;
    music = p.music;
    restoreOpts.dehiss = p.dehiss;
    restoreOpts.declick = p.declick;
    restoreOpts.dehum = p.dehum;
    restoreOpts.strong = p.focus;

    float prev = 20.0f;
    for (size_t i = 0; i < 4; ++i)
    {
        float f = std::clamp (p.crossoverHz[i], 20.0f, (float) (fs * 0.45));
        f = std::max (f, prev * 1.25f);
        xoverTgt[i] = f;
        prev = f;
    }

    if (firstBlock)
    {
        broadGainCur = broadGainTgt;
        bandGainCur = bandGainTgt;
        mbMixCur = mbMixTgt;
        noiseMixCur = noiseMixTgt;
        outGainCur = outGainTgt;
        bypassCur = bypassTgt;
        xoverCur = xoverTgt;
        for (auto& c : chans)
            c->xo.setFrequencies (xoverCur.data());
        firstBlock = false;
    }
}

void DnoxEngine::runVoice (Channel& c, NeuralChannel* nn)
{
    // Pass-through path with exactly the network's latency.
    for (int i = 0; i < kNeuralFrame; ++i)
    {
        c.frameFb[(size_t) i] = c.fbDelay[(size_t) c.fbPos];
        c.fbDelay[(size_t) c.fbPos] = c.frameIn[(size_t) i];
        if (++c.fbPos >= kNeuralLatency)
            c.fbPos = 0;
    }

    bool useNeural = false;
    if (nn != nullptr && ! c.nnFailed)
    {
        float lsnr = 0.0f;
        if (nn->processFrame (c.frameIn.data(), c.frameOut.data(), lsnr))
        {
            if (frameValid (c.frameOut.data(), kNeuralFrame) && std::isfinite (lsnr))
            {
                c.lastLsnr = lsnr;
                useNeural = true;
            }
            else
            {
                // invalid output (NaN/Inf/runaway): never let it reach the audio path.
                // Ask for a fresh network instance and warm up again meanwhile.
                ++stats.neuralFaults;
                nn->requestReset();
                c.nnFrames = 0;
                c.lastLsnr = 0.0f;
            }
        }
        else
        {
            c.nnFailed = true;  // stay in safe pass-through mode
        }
    }

    if (! useNeural)
    {
        c.frameOut = c.frameFb;
        c.lastFrameNeural = false;
        return;
    }

    const int64_t f = c.nnFrames++;
    if (f < kWarmupFrames)
    {
        c.frameOut = c.frameFb;
    }
    else if (f == kWarmupFrames)
    {
        for (int i = 0; i < kNeuralFrame; ++i)
        {
            const float w = (float) (i + 1) / (float) kNeuralFrame;
            c.frameOut[(size_t) i] = lerp (c.frameFb[(size_t) i], c.frameOut[(size_t) i], w);
        }
    }
    c.lastFrameNeural = f >= kWarmupFrames;
}

void DnoxEngine::runFrame (Channel& c, NeuralChannel* nn)
{
    // The MUSIC restorer only runs in MUSIC mode (and on the frame that leaves it).
    if (music || c.lastMusic)
    {
        if (music && ! c.lastMusic)
        {
            // entering MUSIC: prime the restorer with the 3 previous frames (kept in the
            // pass-through delay line) so its output is complete and aligned right away
            c.restorer.reset();
            c.restorer.setOptions (restoreOpts);
            float tmpIn[kNeuralFrame], tmpOut[kNeuralFrame];
            for (int f = 0; f < kNeuralLatency / kNeuralFrame; ++f)
            {
                for (int i = 0; i < kNeuralFrame; ++i)
                    tmpIn[i] = c.fbDelay[(size_t) ((c.fbPos + f * kNeuralFrame + i) % kNeuralLatency)];
                c.restorer.processFrame (tmpIn, tmpOut);
            }
        }
        c.restorer.setOptions (restoreOpts);
        c.restorer.processFrame (c.frameIn.data(), c.frameMusic.data());
        if (! frameValid (c.frameMusic.data(), kNeuralFrame))
        {
            ++stats.dspRecoveries;
            c.restorer.reset();
            c.frameMusic.fill (0.0f);
        }
    }

    if (music)
    {
        if (! c.lastMusic)
        {
            runVoice (c, nn);  // last voice frame -> crossfade into MUSIC
            for (int i = 0; i < kNeuralFrame; ++i)
            {
                const float w = (float) (i + 1) / (float) kNeuralFrame;
                c.frameOut[(size_t) i] = lerp (c.frameOut[(size_t) i], c.frameMusic[(size_t) i], w);
            }
        }
        else
        {
            // keep the pass-through delay line fed for a clean return to VOICE
            for (int i = 0; i < kNeuralFrame; ++i)
            {
                c.fbDelay[(size_t) c.fbPos] = c.frameIn[(size_t) i];
                if (++c.fbPos >= kNeuralLatency)
                    c.fbPos = 0;
            }
            c.frameOut = c.frameMusic;
        }
        c.nnFrames = 0;  // the network warms up again when VOICE is selected
        c.lastFrameNeural = false;
    }
    else
    {
        runVoice (c, nn);
        if (c.lastMusic)
            for (int i = 0; i < kNeuralFrame; ++i)
            {
                const float w = (float) (i + 1) / (float) kNeuralFrame;
                c.frameOut[(size_t) i] = lerp (c.frameMusic[(size_t) i], c.frameOut[(size_t) i], w);
            }
    }
    c.lastMusic = music;
}

void DnoxEngine::process (float* const* io, int numChannels, int numSamples,
                          const EngineParams& params, NeuralSet* neural)
{
    if (chans.empty() || numSamples <= 0)
        return;

    updateTargets (params);
    numChannels = std::min (numChannels, kMaxChannels);

    stats.inPeak = stats.outPeak = 0.0f;
    double inSum = 0, outSum = 0, remSum = 0;
    int total = 0;
    scopeSize = 0;

    int offset = 0;
    while (offset < numSamples)
    {
        const int n = std::min (maxBlock, numSamples - offset);
        float* ptrs[kMaxChannels] {};
        for (int ch = 0; ch < numChannels; ++ch)
            ptrs[ch] = io[ch] + offset;

        // input level
        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < n; ++i)
            {
                const float v = ptrs[ch][i];
                stats.inPeak = std::max (stats.inPeak, std::abs (v));
                inSum += (double) v * v;
            }

        processChunk (ptrs, numChannels, n, neural);

        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < n; ++i)
            {
                const float v = ptrs[ch][i];
                stats.outPeak = std::max (stats.outPeak, std::abs (v));
                outSum += (double) v * v;
            }
        for (int i = 0; i < n; ++i)
            remSum += (double) scopeRemoved[(size_t) i] * scopeRemoved[(size_t) i];

        total += n;
        offset += n;
    }

    const double denom = (double) std::max (1, total * numChannels);
    stats.inRms = (float) std::sqrt (inSum / denom);
    stats.outRms = (float) std::sqrt (outSum / denom);
    stats.removedRms = (float) std::sqrt (remSum / (double) std::max (1, total));

    float lsnr = 0.0f;
    bool active = false;
    for (int ch = 0; ch < numChannels; ++ch)
    {
        lsnr += chans[(size_t) ch]->lastLsnr;
        active = active || chans[(size_t) ch]->lastFrameNeural;
    }
    stats.lsnrDb = lsnr / (float) numChannels;
    stats.neuralActive = active;
    int clicks = 0;
    for (int ch = 0; ch < numChannels; ++ch)
        clicks += chans[(size_t) ch]->restorer.getClicksRepaired();
    stats.clicksRepaired = clicks;
    stats.humHz = chans[0]->restorer.getHumFrequency();
}

void DnoxEngine::processChunk (float* const* io, int numChannels, int n, NeuralSet* neural)
{
    // crossover smoothing (per chunk)
    {
        const double a = 1.0 - std::exp (-(double) n / (kXoverTau * fs));
        bool changed = false;
        for (size_t i = 0; i < 4; ++i)
        {
            const float nv = (float) (xoverCur[i] + (xoverTgt[i] - xoverCur[i]) * a);
            if (std::abs (nv - xoverCur[i]) > 0.01f)
                changed = true;
            xoverCur[i] = std::abs (xoverTgt[i] - nv) < 0.05f ? xoverTgt[i] : nv;
        }
        if (changed)
            for (auto& c : chans)
                c->xo.setFrequencies (xoverCur.data());
    }

    std::fill (scopeOut.begin(), scopeOut.begin() + n, 0.0f);
    std::fill (scopeRemoved.begin(), scopeRemoved.begin() + n, 0.0f);
    const float scopeScale = 1.0f / (float) numChannels;
    const float invN = 1.0f / (float) n;

    // Mono material on a stereo track (the usual case for voice): when L and R are
    // identical, only the left network runs and its result is copied to the right.
    bool linked = false;
    if (numChannels == 2)
    {
        const bool same = std::memcmp (io[0], io[1], sizeof (float) * (size_t) n) == 0;
        identicalChunks = same ? std::min (identicalChunks + 1, 1000000) : 0;
        linked = same && identicalChunks >= 4;
    }
    stats.monoLinked = linked;

    // the crossover only runs in (or while fading into / out of) MULTIBAND
    const bool needXover = mbMixCur > 0.0f || mbMixTgt > 0.0f;
    if (needXover && ! xoverActive)
        for (auto& c : chans)
            c->xo.reset();
    xoverActive = needXover;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        Channel& c = *chans[(size_t) ch];
        float* x = io[ch];

        NeuralChannel* nn = neural != nullptr ? neural->channels[(size_t) ch].get() : nullptr;
        if (linked && ch == 1)
            nn = nullptr;  // R is replaced by L's result below
        if (nn != c.boundNN)
        {
            c.boundNN = nn;
            c.nnFrames = 0;
            c.nnFailed = false;
            if (nn != nullptr)
                nn->setCharacter (focus);
            c.focusSent = focus;
        }
        else if (nn != nullptr && c.focusSent != focus)
        {
            nn->setCharacter (focus);
            c.focusSent = focus;
        }

        auto pushNeural = [&] (float v)
        {
            c.frameIn[(size_t) c.frameFill++] = v;
            if (c.frameFill == kNeuralFrame)
            {
                c.frameFill = 0;
                runFrame (c, nn);
                for (int k = 0; k < kNeuralFrame; ++k)
                {
                    const float y0 = c.post[(size_t) c.postPos];
                    c.post[(size_t) c.postPos] = c.frameOut[(size_t) k];
                    if (++c.postPos >= c.postLen)
                        c.postPos = 0;
                    if (needsResampling)
                        c.down.push (y0, [&] (float y) { c.fifoPush (y); });
                    else
                        c.fifoPush (y0);
                }
            }
        };

        for (int i = 0; i < n; ++i)
        {
            const float v = sanitize (x[i]);  // hosts can send NaN/Inf/huge values
            tmpDry[(size_t) i] = c.dryLine[(size_t) c.dryPos];
            c.dryLine[(size_t) c.dryPos] = v;
            if (++c.dryPos >= dryDelay)
                c.dryPos = 0;

            if (needsResampling)
                c.up.push (v, pushNeural);
            else
                pushNeural (v);
        }

        for (int i = 0; i < n; ++i)
        {
            if (c.rd < c.wr)
                tmpProc[(size_t) i] = c.fifo[(size_t) (c.rd++ & c.fifoMask)];
            else
            {
                tmpProc[(size_t) i] = 0.0f;  // should never happen (prefill covers hold-back)
                ++stats.underruns;
            }
        }

        double bands[5];
        bool chunkBad = false;
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) (i + 1) * invN;
            const float dry = tmpDry[(size_t) i];
            const float res = dry - tmpProc[(size_t) i];  // what the network removes

            // broadband
            const float gB = lerp (broadGainCur, broadGainTgt, t);
            const float remB = gB * res;
            const float outB = dry - remB;

            // multiband
            double remM = 0.0;
            float outM = outB;
            if (needXover)
            {
                c.xo.split ((double) res, bands);
                for (size_t b = 0; b < 5; ++b)
                    remM += (double) lerp (bandGainCur[b], bandGainTgt[b], t) * bands[b];
                const float dryAp = (float) c.xo.allpassDry ((double) dry);
                outM = dryAp - (float) remM;
            }
            else
                remM = (double) remB;

            const float mb = lerp (mbMixCur, mbMixTgt, t);
            const float removed = remB + ((float) remM - remB) * mb;
            const float out = outB + (outM - outB) * mb;

            const float nm = lerp (noiseMixCur, noiseMixTgt, t);
            float y = (out + (removed - out) * nm) * lerp (outGainCur, outGainTgt, t);

            const float bp = lerp (bypassCur, bypassTgt, t);
            y = y + (dry - y) * bp;

            if (! (std::abs (y) <= kMaxSample) || ! std::isfinite (removed))
            {
                chunkBad = true;
                y = dry;  // never output garbage
            }
            x[i] = y;
            const float sc = linked ? (ch == 0 ? 1.0f : 0.0f) : scopeScale;
            scopeOut[(size_t) i] += y * sc;
            scopeRemoved[(size_t) i] += (chunkBad ? 0.0f : removed) * sc * (1.0f - bp);
        }

        if (chunkBad)
        {
            // Self-healing: a non-finite value got into the filter states. Reset them so
            // the channel recovers immediately instead of staying silent.
            ++stats.dspRecoveries;
            c.xo.reset();
            c.restorer.reset();
            for (auto& v : c.fifo)
                if (! (std::abs (v) <= kMaxSample)) v = 0.0f;
        }
    }

    if (linked)
        std::memcpy (io[1], io[0], sizeof (float) * (size_t) n);

    broadGainCur = broadGainTgt;
    bandGainCur = bandGainTgt;
    mbMixCur = mbMixTgt;
    noiseMixCur = noiseMixTgt;
    outGainCur = outGainTgt;
    bypassCur = bypassTgt;
    scopeSize = n;
}

} // namespace dnox
