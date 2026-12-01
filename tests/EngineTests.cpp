// Alpha D-NOX - engine tests.
//  * Mock network (always): latency alignment at every sample rate, random block sizes,
//    no FIFO under-runs, amount law, multiband == broadband with equal bands, bypass.
//  * Real DeepFilterNet3 (when built with DNOX_TEST_REAL_DF): latency constant matches the
//    model, alignment of the real network, noise reduction on white noise, speed.
#include "../Source/dsp/DnoxEngine.h"

#ifdef DNOX_TEST_REAL_DF
 #include "dnox_df.h"
#endif

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>
#include <string>
#include <vector>

using namespace dnox;

static int failures = 0;
#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        if (! (cond)) {                                                    \
            ++failures;                                                    \
            std::printf ("  FAIL %s:%d  ", __FILE__, __LINE__);            \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
        }                                                                  \
    } while (0)

// ---------------------------------------------------------------------------------------
// Mock networks
struct DelayNeural : NeuralChannel
{
    // out = in delayed by kNeuralLatency, scaled by `keep` (keep = 0 -> "removes everything")
    explicit DelayNeural (float k) : keep (k) { line.assign (kNeuralLatency, 0.0f); }
    bool processFrame (const float* in, float* out, float& lsnr) override
    {
        for (int i = 0; i < kNeuralFrame; ++i)
        {
            out[i] = line[(size_t) pos] * keep;
            line[(size_t) pos] = in[i];
            pos = (pos + 1) % kNeuralLatency;
        }
        lsnr = 10.0f;
        return true;
    }
    void setCharacter (bool) override {}
    std::vector<float> line;
    int pos = 0;
    float keep;
};

static std::unique_ptr<NeuralSet> makeMockSet (float keep)
{
    auto s = std::make_unique<NeuralSet>();
    for (auto& c : s->channels)
        c = std::make_unique<DelayNeural> (keep);
    return s;
}

// Runs a full signal through the engine with random block sizes.
static std::vector<float> runEngine (DnoxEngine& e, const std::vector<float>& in, int numCh,
                                     const EngineParams& p, NeuralSet* set, int maxBlock,
                                     unsigned seed, bool randomBlocks = true, int outCh = 0)
{
    std::mt19937 rng (seed);
    std::uniform_int_distribution<int> dist (1, maxBlock * 2);  // also exceeds maxBlock
    std::vector<float> out (in.size());
    std::vector<std::vector<float>> buf ((size_t) numCh);
    size_t pos = 0;
    while (pos < in.size())
    {
        const int n = (int) std::min<size_t> ((size_t) (randomBlocks ? dist (rng) : maxBlock), in.size() - pos);
        float* ptrs[2] {};
        for (int ch = 0; ch < numCh; ++ch)
        {
            buf[(size_t) ch].assign (in.begin() + (long) pos, in.begin() + (long) pos + n);
            ptrs[ch] = buf[(size_t) ch].data();
        }
        e.process (ptrs, numCh, n, p, set);
        std::copy (buf[(size_t) outCh].begin(), buf[(size_t) outCh].begin() + n, out.begin() + (long) pos);
        pos += (size_t) n;
    }
    return out;
}

static std::vector<float> testSignal (int fs, double seconds, unsigned seed)
{
    // band-limited "speech-like" test signal: a few sines + filtered noise, < 12 kHz
    std::mt19937 rng (seed);
    std::normal_distribution<float> nd (0.0f, 1.0f);
    const size_t n = (size_t) (fs * seconds);
    std::vector<float> s (n);
    double lp = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / fs;
        lp += 0.02 * ((double) nd (rng) - lp);
        s[i] = (float) (0.25 * std::sin (2 * 3.14159265 * 220.0 * t)
                        + 0.15 * std::sin (2 * 3.14159265 * 1375.0 * t + 0.3)
                        + 0.08 * std::sin (2 * 3.14159265 * 4100.0 * t + 1.1)
                        + 0.04 * std::sin (2 * 3.14159265 * 7520.0 * t + 2.0)
                        + 0.002 * lp);
    }
    return s;
}

#ifdef DNOX_TEST_REAL_DF
static int bestLag (const std::vector<float>& a, const std::vector<float>& b, int maxLag, size_t from)
{
    // lag L maximising sum a[i] * b[i + L]
    int best = 0;
    double bestV = -1e300;
    for (int L = 0; L <= maxLag; ++L)
    {
        double s = 0;
        for (size_t i = from; i + (size_t) L < b.size() && i < a.size(); ++i)
            s += (double) a[i] * b[i + (size_t) L];
        if (s > bestV) { bestV = s; best = L; }
    }
    return best;
}

#endif

static double rms (const std::vector<float>& v, size_t from, size_t to)
{
    double s = 0;
    to = std::min (to, v.size());
    for (size_t i = from; i < to; ++i) s += (double) v[i] * v[i];
    return std::sqrt (s / (double) std::max<size_t> (1, to - from));
}

static void testMockAlignment()
{
    const int rates[] = { 44100, 48000, 32000, 88200, 96000, 176400, 192000 };
    for (int fs : rates)
    {
        for (int maxBlock : { 32, 256, 1024 })
        {
            DnoxEngine e;
            e.prepare (fs, maxBlock, 2);
            const int L = e.getLatencySamples();
            auto set = makeMockSet (1.0f);  // identity network
            EngineParams p;
            p.amount = 1.0f;
            const auto in = testSignal (fs, 1.5, 7);
            const auto out = runEngine (e, in, 2, p, set.get(), maxBlock, (unsigned) fs + (unsigned) maxBlock, true,
                                        maxBlock == 256 ? 1 : 0);  // also verify the (staggered) right channel

            CHECK (e.getStats().underruns == 0, "fs=%d block=%d underruns=%u", fs, maxBlock, e.getStats().underruns);

            // after warm-up the output must equal the input delayed by exactly L
            const size_t from = (size_t) fs / 2;
            double err = 0, ref = 0;
            for (size_t i = from; i + (size_t) L < out.size(); ++i)
            {
                const double d = (double) out[i + (size_t) L] - in[i];
                err += d * d;
                ref += (double) in[i] * in[i];
            }
            const double snr = 10.0 * std::log10 (ref / std::max (err, 1e-30));
            CHECK (snr > 60.0, "fs=%d block=%d latency=%d alignment SNR %.1f dB", fs, maxBlock, L, snr);
            if (maxBlock == 256)
                std::printf ("  fs=%6d  latency=%5d samples (%.2f ms)  alignment SNR=%.1f dB\n", fs, L,
                             1000.0 * L / fs, snr);
        }
    }
}

static void testAmountLaw()
{
    const int fs = 44100;
    for (float amount : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        for (bool mb : { false, true })
        {
            DnoxEngine e;
            e.prepare (fs, 512, 1);
            auto set = makeMockSet (0.0f);  // network removes everything
            EngineParams p;
            p.amount = amount;
            p.multiband = mb;
            const auto in = testSignal (fs, 1.0, 3);
            const auto out = runEngine (e, in, 1, p, set.get(), 512, 11);
            const double expectGain = 1.0 - amountToRemoveFactor (amount);
            const double r = rms (out, (size_t) fs / 2, out.size()) / rms (in, (size_t) fs / 2 - (size_t) e.getLatencySamples(), in.size() - (size_t) e.getLatencySamples());
            const double expDb = 20 * std::log10 (std::max (expectGain, 1e-6));
            const double gotDb = 20 * std::log10 (std::max (r, 1e-6));
            CHECK (std::abs (gotDb - expDb) < 0.5 || (expDb < -100 && gotDb < -60),
                   "amount=%.2f mb=%d expected %.2f dB got %.2f dB", amount, (int) mb, expDb, gotDb);
        }
    }
}

static void testNoiseOnlyAndBypass()
{
    const int fs = 48000;
    DnoxEngine e;
    e.prepare (fs, 256, 1);
    const int L = e.getLatencySamples();
    auto set = makeMockSet (0.0f);
    const auto in = testSignal (fs, 1.0, 5);

    EngineParams p;
    p.amount = 1.0f;
    p.noiseOnly = true;  // removed signal == whole input
    auto out = runEngine (e, in, 1, p, set.get(), 256, 1);
    double err = 0;
    for (size_t i = (size_t) fs / 2; i + (size_t) L < out.size(); ++i)
        err = std::max (err, (double) std::abs (out[i + (size_t) L] - in[i]));
    CHECK (err < 1e-4, "noise-only monitor max error %g", err);

    DnoxEngine e2;
    e2.prepare (fs, 256, 1);
    p.noiseOnly = false;
    p.bypass = true;
    out = runEngine (e2, in, 1, p, set.get(), 256, 2);
    err = 0;
    for (size_t i = 0; i + (size_t) L < out.size(); ++i)
        err = std::max (err, (double) std::abs (out[i + (size_t) L] - in[i]));
    CHECK (err < 1e-6, "bypass is not a pure delay (max error %g)", err);
}

static void testNoNetworkPassThrough()
{
    const int fs = 44100;
    DnoxEngine e;
    e.prepare (fs, 128, 2);
    const int L = e.getLatencySamples();
    EngineParams p;
    p.amount = 1.0f;
    const auto in = testSignal (fs, 1.0, 9);
    const auto out = runEngine (e, in, 2, p, nullptr, 128, 3);
    double err = 0, ref = 0;
    for (size_t i = (size_t) fs / 4; i + (size_t) L < out.size(); ++i)
    {
        const double d = (double) out[i + (size_t) L] - in[i];
        err += d * d;
        ref += (double) in[i] * in[i];
    }
    CHECK (10 * std::log10 (ref / std::max (err, 1e-30)) > 60.0, "pass-through while model is loading is not transparent");
}

// A network that goes bad (NaN) after some frames, until it is reset.
struct FlakyNeural : NeuralChannel
{
    FlakyNeural() { line.assign (kNeuralLatency, 0.0f); }
    bool processFrame (const float* in, float* out, float& lsnr) override
    {
        if (resetPending) { std::fill (line.begin(), line.end(), 0.0f); poisoned = false; resetPending = false; ++resets; }
        if (++frames == 300) poisoned = true;  // after 3 s the "network" outputs NaN forever
        for (int i = 0; i < kNeuralFrame; ++i)
        {
            out[i] = poisoned ? std::nanf ("") : line[(size_t) pos];
            line[(size_t) pos] = in[i];
            pos = (pos + 1) % kNeuralLatency;
        }
        lsnr = 10.0f;
        return true;
    }
    void setCharacter (bool) override {}
    void requestReset() override { resetPending = true; }
    std::vector<float> line;
    int pos = 0, frames = 0, resets = 0;
    bool poisoned = false, resetPending = false;
};

static void testSelfHealing()
{
    const int fs = 44100;
    for (bool mb : { false, true })
    {
        DnoxEngine e;
        e.prepare (fs, 512, 2);
        auto set = std::make_unique<NeuralSet>();
        for (auto& c : set->channels) c = std::make_unique<FlakyNeural>();
        EngineParams p;
        p.amount = 1.0f;
        p.multiband = mb;
        auto in = testSignal (fs, 8.0, 2);
        // the host also sends a burst of garbage at 5 s
        for (int i = 0; i < 64; ++i) in[(size_t) fs * 5 + (size_t) i] = (i % 2) ? std::numeric_limits<float>::infinity () : std::nanf ("");
        const auto out = runEngine (e, in, 2, p, set.get(), 512, 77);
        bool finite = true;
        for (float v : out) finite = finite && std::isfinite (v);
        CHECK (finite, "non-finite output with a failing network / NaN input (mb=%d)", (int) mb);
        // the last second must be audio again (not silence)
        const double r = rms (out, out.size() - (size_t) fs, out.size());
        CHECK (r > 0.05, "audio did not come back after a fault (mb=%d, rms %.4f)", (int) mb, r);
        const auto* f0 = static_cast<FlakyNeural*> (set->channels[0].get());
        CHECK (f0->resets >= 1, "network reset not requested");
        std::printf ("  self-healing mb=%d: faults %u, recoveries %u, resets %d, tail rms %.3f\n", (int) mb,
                     e.getStats().neuralFaults, e.getStats().dspRecoveries, f0->resets, r);
    }
}

struct CountingNeural : DelayNeural
{
    CountingNeural() : DelayNeural (0.25f) {}
    bool processFrame (const float* in, float* out, float& lsnr) override { ++calls; return DelayNeural::processFrame (in, out, lsnr); }
    int calls = 0;
};

static void testMonoLink()
{
    const int fs = 44100;
    DnoxEngine e;
    e.prepare (fs, 512, 2);
    auto set = std::make_unique<NeuralSet>();
    set->channels[0] = std::make_unique<CountingNeural>();
    set->channels[1] = std::make_unique<CountingNeural>();
    EngineParams p;
    p.amount = 1.0f;
    const auto in = testSignal (fs, 4.0, 3);
    // dual-mono input: identical L/R
    std::vector<float> L (512), R (512);
    double maxDiff = 0;
    for (size_t pos = 0; pos + 512 <= in.size(); pos += 512)
    {
        std::copy (in.begin() + (long) pos, in.begin() + (long) pos + 512, L.begin());
        R = L;
        float* ptrs[2] = { L.data(), R.data() };
        e.process (ptrs, 2, 512, p, set.get());
        for (int i = 0; i < 512; ++i) maxDiff = std::max (maxDiff, (double) std::abs (L[(size_t) i] - R[(size_t) i]));
    }
    const int cl = static_cast<CountingNeural*> (set->channels[0].get())->calls;
    const int cr = static_cast<CountingNeural*> (set->channels[1].get())->calls;
    std::printf ("  mono link: L network frames %d, R network frames %d, max L/R diff %g\n", cl, cr, maxDiff);
    CHECK (cr < cl / 10, "right network still running on dual-mono input (%d vs %d)", cr, cl);
    CHECK (maxDiff == 0.0, "linked outputs differ");
    CHECK (e.getStats().monoLinked, "mono link not reported");

    // true stereo afterwards: both networks run again, output finite
    for (size_t pos = 0; pos + 512 <= in.size(); pos += 512)
    {
        std::copy (in.begin() + (long) pos, in.begin() + (long) pos + 512, L.begin());
        for (int i = 0; i < 512; ++i) R[(size_t) i] = -0.5f * L[(size_t) i];
        float* ptrs[2] = { L.data(), R.data() };
        e.process (ptrs, 2, 512, p, set.get());
    }
    const int cr2 = static_cast<CountingNeural*> (set->channels[1].get())->calls;
    CHECK (cr2 > cr + 300, "right network did not resume on stereo input");
    CHECK (! e.getStats().monoLinked, "still linked on stereo input");
}

static void testMusicMode()
{
    for (int fs : { 44100, 48000, 96000 })
    {
        // all restoration off -> must be transparent and aligned with the voice path latency
        DnoxEngine e;
        e.prepare (fs, 512, 2);
        const int L = e.getLatencySamples();
        EngineParams p;
        p.amount = 1.0f;
        p.music = true;
        p.dehiss = p.declick = p.dehum = false;
        const auto in = testSignal (fs, 1.5, 4);
        const auto out = runEngine (e, in, 2, p, nullptr, 512, 9);
        double err = 0, ref = 0;
        for (size_t i = (size_t) fs / 2; i + (size_t) L < out.size(); ++i)
        {
            const double d = (double) out[i + (size_t) L] - in[i];
            err += d * d;
            ref += (double) in[i] * in[i];
        }
        const double snr = 10 * std::log10 (ref / std::max (err, 1e-30));
        std::printf ("  MUSIC transparent fs=%d SNR %.1f dB\n", fs, snr);
        CHECK (snr > 60.0, "music mode (all off) not transparent at %d: %.1f dB", fs, snr);
        CHECK (e.getStats().underruns == 0, "music underruns");
    }

    // hiss on music: noise must go down, music must stay
    {
        const int fs = 44100;
        DnoxEngine e;
        e.prepare (fs, 256, 1);
        const int L = e.getLatencySamples();
        EngineParams p;
        p.amount = 1.0f;
        p.music = true;
        p.dehiss = true;
        p.declick = true;
        std::mt19937 rng (3);
        std::normal_distribution<float> nd (0.0f, 1.0f);
        const auto clean = testSignal (fs, 6.0, 8);
        auto noisy = clean;
        for (auto& v : noisy) v += 0.01f * nd (rng);
        const auto out = runEngine (e, noisy, 1, p, nullptr, 256, 4);
        auto snrOf = [&] (const std::vector<float>& y, int lat) {
            double err = 0, ref = 0;
            for (size_t i = (size_t) fs * 3; i + (size_t) lat < y.size(); ++i)
            {
                const double d = (double) y[i + (size_t) lat] - clean[i];
                err += d * d;
                ref += (double) clean[i] * clean[i];
            }
            return 10 * std::log10 (ref / std::max (err, 1e-30));
        };
        const double before = snrOf (noisy, 0), after = snrOf (out, L);
        std::printf ("  MUSIC de-hiss @44.1k: SNR %.1f dB -> %.1f dB\n", before, after);
        CHECK (after > before + 5.0, "de-hiss improvement too small (%.1f -> %.1f)", before, after);
    }

    // switching VOICE <-> MUSIC while running: no under-runs, no NaN
    {
        DnoxEngine e;
        e.prepare (48000, 128, 2);
        auto set = makeMockSet (1.0f);
        const auto in = testSignal (48000, 0.2, 1);
        bool bad = false;
        for (int round = 0; round < 12; ++round)
        {
            EngineParams p;
            p.music = (round % 2) == 1;
            const auto out = runEngine (e, in, 2, p, set.get(), 128, (unsigned) round);
            for (float v : out) bad = bad || ! std::isfinite (v);
        }
        CHECK (! bad, "non-finite output while switching modes");
        CHECK (e.getStats().underruns == 0, "underruns while switching modes");
    }
}

#ifdef DNOX_TEST_REAL_DF
struct RealNeural : NeuralChannel
{
    explicit RealNeural (DnoxDf* s) : st (s) {}
    ~RealNeural() override { dnox_df_free (st); }
    bool processFrame (const float* in, float* out, float& lsnr) override
    {
        return dnox_df_process (st, in, out, &lsnr) == 0;
    }
    void setCharacter (bool f) override { dnox_df_set_character (st, f ? 1 : 0); }
    DnoxDf* st;
};

static void testRealNetwork()
{
    auto t0 = std::chrono::steady_clock::now();
    DnoxDf* a = dnox_df_create();
    auto t1 = std::chrono::steady_clock::now();
    CHECK (a != nullptr, "dnox_df_create failed");
    if (a == nullptr)
        return;
    DnoxDf* b = dnox_df_clone (a);
    auto t2 = std::chrono::steady_clock::now();
    CHECK (b != nullptr, "dnox_df_clone failed");
    std::printf ("  model load %.0f ms, clone %.0f ms\n",
                 std::chrono::duration<double, std::milli> (t1 - t0).count(),
                 std::chrono::duration<double, std::milli> (t2 - t1).count());

    CHECK (dnox_df_frame_size (a) == (size_t) kNeuralFrame, "frame size %zu", dnox_df_frame_size (a));
    CHECK (dnox_df_sample_rate (a) == (size_t) kNeuralRate, "sample rate %zu", dnox_df_sample_rate (a));
    CHECK (dnox_df_latency (a) == (size_t) kNeuralLatency, "model latency %zu != %d", dnox_df_latency (a), kNeuralLatency);

    // Empirical latency of the raw network: synthetic voiced signal (pulse train through
    // formant resonators) must come out time-aligned at kNeuralLatency.
    const int fs = kNeuralRate;
    const size_t N = (size_t) fs * 3;
    std::vector<float> voice (N, 0.0f), noisy (N), out (N, 0.0f);
    {
        double y1[3] = {}, y2[3] = {};
        const double fr[3] = { 700, 1220, 2600 }, bw[3] = { 130, 70, 160 };
        double phase = 0.0;
        for (size_t i = 0; i < N; ++i)
        {
            const double f0 = 110.0 + 25.0 * std::sin (2 * 3.14159265 * 0.7 * (double) i / fs);
            phase += f0 / fs;
            double x = 0.0;
            if (phase >= 1.0) { phase -= 1.0; x = 1.0; }
            double s = 0.0;
            for (int k = 0; k < 3; ++k)
            {
                const double r = std::exp (-3.14159265 * bw[k] / fs);
                const double c = 2 * r * std::cos (2 * 3.14159265 * fr[k] / fs);
                const double y = x + c * y1[k] - r * r * y2[k];
                y2[k] = y1[k]; y1[k] = y;
                s += y;
            }
            // syllable envelope
            const double env = 0.5 + 0.5 * std::sin (2 * 3.14159265 * 3.0 * (double) i / fs);
            voice[i] = (float) (0.02 * s * env);
        }
    }
    std::mt19937 rng (42);
    std::normal_distribution<float> nd (0.0f, 1.0f);
    for (size_t i = 0; i < N; ++i)
        noisy[i] = voice[i] + 0.01f * nd (rng);

    double worst = 0.0, sum = 0.0;
    int frames = 0;
    for (size_t pos = 0; pos + kNeuralFrame <= N; pos += kNeuralFrame)
    {
        float lsnr = 0;
        auto s0 = std::chrono::steady_clock::now();
        const int r = dnox_df_process (a, noisy.data() + pos, out.data() + pos, &lsnr);
        auto s1 = std::chrono::steady_clock::now();
        CHECK (r == 0, "dnox_df_process failed");
        const double ms = std::chrono::duration<double, std::milli> (s1 - s0).count();
        worst = std::max (worst, ms);
        sum += ms;
        ++frames;
    }
    std::printf ("  DF frame time: avg %.3f ms, worst %.3f ms (frame = 10 ms) -> RTF %.3f\n",
                 sum / frames, worst, (sum / frames) / 10.0);

    const int lag = bestLag (voice, out, 4000, (size_t) fs / 2);
    std::printf ("  measured DF lag %d samples (expected %d)\n", lag, kNeuralLatency);
    CHECK (std::abs (lag - kNeuralLatency) <= 2, "measured DF lag %d != %d", lag, kNeuralLatency);

    // noise reduction on noise only
    {
        std::vector<float> wn ((size_t) fs * 2), o (wn.size());
        for (auto& v : wn) v = 0.03f * nd (rng);
        for (size_t pos = 0; pos + kNeuralFrame <= wn.size(); pos += kNeuralFrame)
            dnox_df_process (b, wn.data() + pos, o.data() + pos, nullptr);
        const double rin = rms (wn, (size_t) fs / 2, wn.size());
        const double rout = rms (o, (size_t) fs / 2, o.size());
        const double red = 20 * std::log10 (rin / std::max (rout, 1e-9));
        std::printf ("  white noise reduction: %.1f dB\n", red);
        CHECK (red > 15.0, "noise reduction only %.1f dB", red);
    }

    // full engine with the real network at 44.1 kHz, stereo, random block sizes
    {
        auto set = std::make_unique<NeuralSet>();
        set->channels[0] = std::make_unique<RealNeural> (dnox_df_create());
        set->channels[1] = std::make_unique<RealNeural> (dnox_df_clone (static_cast<RealNeural*> (set->channels[0].get())->st));
        DnoxEngine e;
        e.prepare (44100, 512, 2);
        EngineParams p;
        p.amount = 1.0f;
        p.focus = true;
        std::vector<float> in ((size_t) 44100 * 2);
        for (auto& v : in) v = 0.03f * nd (rng);
        const auto o = runEngine (e, in, 2, p, set.get(), 512, 5);
        CHECK (e.getStats().underruns == 0, "underruns with real network");
        const double red = 20 * std::log10 (rms (in, 22050, in.size()) / std::max (rms (o, 22050, o.size()), 1e-9));
        std::printf ("  engine @44.1k FOCUS, white noise reduction: %.1f dB\n", red);
        CHECK (red > 15.0, "engine noise reduction only %.1f dB", red);
    }

    dnox_df_free (a);
    dnox_df_free (b);

    // ---- soak: 8 minutes of hostile material through the full engine (stereo, 44.1k)
    {
        std::printf ("  soak test: 8 min of mixed material...\n");
        auto set = std::make_unique<NeuralSet>();
        DnoxDf* p0 = dnox_df_create();
        set->channels[0] = std::make_unique<RealNeural> (dnox_df_clone (p0));
        set->channels[1] = std::make_unique<RealNeural> (dnox_df_clone (p0));
        dnox_df_free (p0);
        DnoxEngine e;
        const int sfs = 44100;
        e.prepare (sfs, 512, 2);
        EngineParams p;
        p.amount = 0.8f;
        std::mt19937 r2 (9);
        std::normal_distribution<float> g (0.0f, 1.0f);
        const int segs = 16;  // 30 s each
        bool finite = true, silentLock = false;
        std::vector<float> L (512), R (512);
        double t = 0.0;
        for (int sgi = 0; sgi < segs; ++sgi)
        {
            const int kind = sgi % 8;
            double segIn = 0, segOut = 0;
            const int blocks = sfs * 30 / 512;
            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < 512; ++i, t += 1.0 / sfs)
                {
                    const double voice = 0.2 * std::sin (2 * 3.14159 * 150 * t) * (0.5 + 0.5 * std::sin (2 * 3.14159 * 3 * t))
                                         + 0.1 * std::sin (2 * 3.14159 * 900 * t) * (0.5 + 0.5 * std::sin (2 * 3.14159 * 2.3 * t));
                    float v = 0.0f;
                    switch (kind)
                    {
                        case 0: v = (float) voice + 0.02f * g (r2); break;            // speech-like + noise
                        case 1: v = 0.0f; break;                                     // digital silence
                        case 2: v = 2e-6f * g (r2); break;                           // -115 dB noise floor (above DF skip threshold)
                        case 3: v = (float) (4.0 * voice) + 0.5f * g (r2); break;    // very hot, > 0 dBFS
                        case 4: v = 0.5f + 0.01f * g (r2); break;                    // DC offset
                        case 5: v = g (r2); break;                                   // full-scale noise
                        case 6: v = (float) std::sin (2 * 3.14159 * (50 + 20000 * std::fmod (t, 5.0) / 5.0) * t); break; // sweep
                        default: v = (float) voice + 0.005f * g (r2); break;
                    }
                    L[(size_t) i] = v;
                    R[(size_t) i] = kind == 4 ? -v : v;
                    segIn += (double) v * v;
                }
                float* ptrs[2] = { L.data(), R.data() };
                p.focus = (b / 300) % 2 == 1;
                p.multiband = sgi % 3 == 0;
                e.process (ptrs, 2, 512, p, set.get());
                for (int i = 0; i < 512; ++i)
                {
                    finite = finite && std::isfinite (L[(size_t) i]) && std::isfinite (R[(size_t) i]);
                    segOut += (double) L[(size_t) i] * L[(size_t) i];
                }
            }
            // pass-through check: the network must not lock into silence -> the NEXT
            // segment's dry share (amount 80%) must still come out
            if (kind == 0 || kind == 7)
                silentLock = silentLock || segOut < 1e-5 * segIn;  // amount 80% keeps >= -43 dB of dry
            std::printf ("    seg %2d kind %d  in %7.1f dB  out %7.1f dB  faults %u  recoveries %u\n", sgi, kind,
                         10 * std::log10 (segIn / blocks / 512 + 1e-30), 10 * std::log10 (segOut / blocks / 512 + 1e-30),
                         e.getStats().neuralFaults, e.getStats().dspRecoveries);
        }
        CHECK (finite, "soak: non-finite output");
        CHECK (! silentLock, "soak: output stuck silent on speech segments");
        CHECK (e.getStats().underruns == 0, "soak: underruns");
    }
}
#endif

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    std::printf ("[mock] alignment / latency / block sizes\n");
    testMockAlignment();
    std::printf ("[mock] amount law (broadband + multiband)\n");
    testAmountLaw();
    std::printf ("[mock] noise monitor + bypass\n");
    testNoiseOnlyAndBypass();
    std::printf ("[mock] pass-through while loading\n");
    testNoNetworkPassThrough();
    std::printf ("[music] restoration mode\n");
    testMusicMode();
    std::printf ("[mock] mono link (one network for dual-mono tracks)\n");
    testMonoLink();
    std::printf ("[mock] self-healing (NaN network / NaN input)\n");
    testSelfHealing();
#ifdef DNOX_TEST_REAL_DF
    std::printf ("[real] DeepFilterNet3\n");
    testRealNetwork();
#endif
    if (failures == 0)
        std::printf ("ALL TESTS PASSED\n");
    else
        std::printf ("%d CHECK(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
