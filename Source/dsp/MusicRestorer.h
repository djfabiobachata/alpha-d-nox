// Alpha D-NOX - MUSIC restoration chain (for old songs / vinyl / shellac / tape).
//
// The speech network treats music as noise, so music uses this dedicated, music-safe
// chain instead. It runs at 48 kHz on 480-sample frames, mono, and has EXACTLY the
// same input->output delay as the neural core (dnox::kNeuralLatency = 1440 samples),
// so the engine's amount / multiband / noise-monitor / bypass logic is shared.
//
//   1. DE-CLICK  (480 samples lookahead): detects impulsive clicks and crackle on the
//      2nd-difference signal against a robust (median) local scale, and rebuilds the
//      damaged samples by autoregressive (LPC) interpolation from both sides. Longer events (real transients) are
//      left untouched.
//   2. DE-HUM    50 or 60 Hz mains hum + 7 harmonics, very narrow notches; the mains
//      frequency is detected automatically.
//   3. DE-HISS   STFT (1440-sample window, 480 hop, 960 delay) Wiener filter with
//      decision-directed SNR and minimum-statistics noise tracking: removes stationary
//      hiss / surface noise while sustained musical tones (above the floor) are kept.
#pragma once

#include <array>
#include <complex>
#include <cstdint>
#include <vector>

namespace dnox
{

struct RestoreOptions
{
    bool dehiss = true;
    bool declick = true;
    bool dehum = false;
    bool strong = false;  // FOCUS character -> stronger hiss reduction
};

class MusicRestorer
{
public:
    static constexpr int kFrame = 480;
    static constexpr int kWin = 1440;
    static constexpr int kFft = 2048;
    static constexpr int kBins = kFft / 2 + 1;
    static constexpr int kLatency = kFrame + (kWin - kFrame); // 480 declick + 960 STFT

    MusicRestorer();
    void reset();
    void setOptions (const RestoreOptions& o) noexcept { opts = o; }

    /** Processes one 480-sample frame; out = restored input delayed by kLatency. */
    void processFrame (const float* in, float* out);

    int getClicksRepaired() const noexcept { return clicks; }
    int getHumFrequency() const noexcept { return humIs60 ? 60 : 50; }

private:
    void declickFrame (float* frameOut);
    void repairGap (float* x, int n, int start, int end);
    void dehumFrame (float* x);
    void dehissFrame (const float* in, float* out);

    RestoreOptions opts;

    // --- de-click
    std::array<float, 3 * kFrame> dcBuf {};
    std::vector<float> dAbs, dTmp;
    std::vector<double> gapFwd, gapBwd;
    std::array<double, 400> arWin {};
    int dcFrames = 0;
    int clicks = 0;

    // --- de-hum (two notch banks: 50 and 60 Hz families)
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        inline double tick (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    static constexpr int kHarm = 8;
    std::array<Biquad, kHarm> bank50, bank60;
    double humE50 = 0, humE60 = 0;
    bool humIs60 = false;
    float humMix = 0.0f;  // smoothed on/off

    // --- de-hiss (STFT)
    std::array<float, kWin> anaBuf {};
    std::array<float, kWin> olaBuf {};
    std::array<float, kWin> window {};
    std::vector<std::complex<double>> fftBuf, twiddle;
    std::vector<int> bitrev;
    std::array<double, kBins> rawNoise {};
    std::array<double, 32> medTmp {};
    std::array<double, kBins> psd {}, noise {}, prevPow {}, gainPrev {}, minCur {}, gains {};
    static constexpr int kSub = 8;        // sub-windows for minimum statistics
    static constexpr int kSubLen = 24;    // frames per sub-window (~0.24 s) -> 1.9 s memory
    std::array<std::array<double, kBins>, kSub> subMins {};
    int subIdx = 0, subCount = 0, subFilled = 0;
    int64_t hissFrames = 0;
    double hissMix = 0.0;
    int64_t trackedFrames = 0;

    void fft (bool inverse);
};

} // namespace dnox
