// Alpha D-NOX - real-time engine (host-rate <-> 48 kHz neural core, latency handling,
// broadband / multiband reduction amount, noise monitor, bypass).
//
// Pure C++17, no framework dependency, so it can be unit-tested on its own.
#pragma once

#include "Crossover.h"
#include "MusicRestorer.h"
#include "Resampler.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace dnox
{

/** Largest sample magnitude accepted anywhere in the engine (about +40 dBFS). */
constexpr float kMaxSample = 100.0f;

constexpr int kNeuralRate = 48000;
constexpr int kNeuralFrame = 480;     // 10 ms
constexpr int kNeuralLatency = 1440;  // samples @ 48 kHz (STFT overlap 480 + lookahead 2 x 480)
constexpr int kMaxChannels = 2;
/** Channels have their neural frames staggered by half a frame (so the heavy work of
    L and R never lands in the same host buffer); compensated by an extra frame of delay. */
constexpr int kNeuralPathDelay = kNeuralLatency + kNeuralFrame;  // samples @ 48 kHz

/** One mono neural denoiser instance working at 48 kHz with 480-sample frames. */
class NeuralChannel
{
public:
    virtual ~NeuralChannel() = default;
    /** Must output the input delayed by kNeuralLatency samples (denoised). */
    virtual bool processFrame (const float* in, float* out, float& lsnrDb) = 0;
    virtual void setCharacter (bool focus) = 0;
    /** Called (audio thread, must not block) when the instance produced invalid output:
        the implementation should switch to a fresh instance as soon as one is available. */
    virtual void requestReset() {}
};

/** A ready-to-use set of neural channels (one per audio channel). */
struct NeuralSet
{
    std::array<std::unique_ptr<NeuralChannel>, kMaxChannels> channels;
};

struct EngineParams
{
    float amount = 0.7f;                         // D-NOX knob, 0..1
    bool multiband = false;
    std::array<float, 5> bandAmount { 1, 1, 1, 1, 1 };  // 0..1, scales D-NOX per band
    std::array<float, 4> crossoverHz { 150.0f, 600.0f, 2500.0f, 7000.0f };
    bool focus = false;                          // character: NATURAL / FOCUS
    bool noiseOnly = false;                      // listen to what is removed
    float outputGain = 1.0f;                     // linear
    bool bypass = false;
    bool music = false;                          // SOURCE: false = VOICE (neural), true = MUSIC (restore)
    bool dehiss = true, declick = true, dehum = false;  // MUSIC options
};

struct EngineStats
{
    float inPeak = 0, outPeak = 0;
    float inRms = 0, outRms = 0;
    float removedRms = 0;
    float lsnrDb = 0;
    bool neuralActive = false;
    bool monoLinked = false;     // L == R: one network instance serves both channels
    uint32_t underruns = 0;
    int clicksRepaired = 0;
    int humHz = 50;
    uint32_t neuralFaults = 0;   // invalid frames from the network (replaced by pass-through)
    uint32_t dspRecoveries = 0;  // non-finite values caught in the engine (states reset)
};

/** Reduction (dB) applied at a given amount (0..1). Returns >= 999 for "full". */
float amountToReductionDb (float amount) noexcept;
/** Linear factor of the removed signal that is subtracted from the dry signal. */
float amountToRemoveFactor (float amount) noexcept;

class DnoxEngine
{
public:
    DnoxEngine();
    ~DnoxEngine();

    void prepare (double sampleRate, int maximumBlockSize, int numChannels);
    void reset();

    /** Total plugin latency at the current host sample rate. */
    int getLatencySamples() const noexcept { return latency; }

    /** In-place processing. `neural` may be null (not loaded yet): the engine then
        passes the dry signal through with identical latency. */
    void process (float* const* io, int numChannels, int numSamples,
                  const EngineParams& params, NeuralSet* neural);

    const EngineStats& getStats() const noexcept { return stats; }
    /** Mono scope data of the last processed block (size = last block size). */
    const float* getScopeOutput() const noexcept { return scopeOut.data(); }
    const float* getScopeRemoved() const noexcept { return scopeRemoved.data(); }
    int getScopeSize() const noexcept { return scopeSize; }

private:
    struct Channel;
    void processChunk (float* const* io, int numChannels, int n, NeuralSet* neural);
    void runFrame (Channel& c, NeuralChannel* nn);
    void runVoice (Channel& c, NeuralChannel* nn);
    void updateTargets (const EngineParams& p);

    std::vector<std::unique_ptr<Channel>> chans;
    double fs = 48000.0;
    int fsInt = 48000;
    bool needsResampling = false;
    int maxBlock = 512;
    int numCh = 2;
    int prefill = 0;
    int dryDelay = 0;
    int latency = 0;

    // smoothed controls (per block ramps)
    std::array<float, 5> bandGainCur {}, bandGainTgt {};
    float broadGainCur = 0, broadGainTgt = 0;
    float mbMixCur = 0, mbMixTgt = 0;
    float noiseMixCur = 0, noiseMixTgt = 0;
    float outGainCur = 1, outGainTgt = 1;
    float bypassCur = 0, bypassTgt = 0;
    std::array<float, 4> xoverCur { 150.0f, 600.0f, 2500.0f, 7000.0f };
    std::array<float, 4> xoverTgt { 150.0f, 600.0f, 2500.0f, 7000.0f };
    bool focus = false;
    bool music = false;
    int identicalChunks = 0;
    bool xoverActive = false;
    RestoreOptions restoreOpts;
    bool firstBlock = true;

    std::vector<float> tmpDry, tmpProc, scopeOut, scopeRemoved;
    int scopeSize = 0;
    EngineStats stats;
};

} // namespace dnox
