// Alpha D-NOX - MUSIC restoration chain implementation.
#include "MusicRestorer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dnox
{

namespace
{
constexpr double kTwoPi = 6.283185307179586;
constexpr double kFs = 48000.0;

// de-click
constexpr float kClickThreshold = 11.0f;   // x median |2nd difference|
constexpr int kClickMaxLen = 120;          // 2.5 ms: longer events are real transients
constexpr int kClickPadBefore = 8;
constexpr int kClickPadAfter = 10;
constexpr int kMaxRepairsPerFrame = 24;   // bounds the CPU cost per 10 ms frame
constexpr int kIsoWindow = 144;           // 3 ms of context on each side
constexpr float kIsoRatio = 0.18f;         // context RMS must stay below 18% of the click peak

// de-hiss
constexpr double kPsdSmooth = 0.80;
constexpr double kMinBias = 2.5;
constexpr double kDecisionDirected = 0.96;
constexpr int kHissWarmup = 25;            // frames before the noise estimate is trusted
constexpr int kMedianHalf = 12;            // +-12 bins (~ +-280 Hz)
} // namespace

MusicRestorer::MusicRestorer()
{
    for (int i = 0; i < kWin; ++i)
        window[(size_t) i] = (float) std::sqrt (0.5 - 0.5 * std::cos (kTwoPi * (double) i / (double) kWin));

    fftBuf.resize ((size_t) kFft);
    twiddle.resize ((size_t) kFft / 2);
    for (int i = 0; i < kFft / 2; ++i)
        twiddle[(size_t) i] = std::polar (1.0, -kTwoPi * (double) i / (double) kFft);
    bitrev.resize ((size_t) kFft);
    int bits = 0;
    while ((1 << bits) < kFft) ++bits;
    for (int i = 0; i < kFft; ++i)
    {
        int r = 0;
        for (int b = 0; b < bits; ++b)
            if (i & (1 << b)) r |= 1 << (bits - 1 - b);
        bitrev[(size_t) i] = r;
    }

    auto design = [] (std::array<Biquad, kHarm>& bank, double f0) {
        for (int h = 0; h < kHarm; ++h)
        {
            const double f = f0 * (double) (h + 1);
            const double bw = 4.0;  // Hz
            const double w0 = kTwoPi * f / kFs;
            const double alpha = std::sin (w0) / (2.0 * (f / bw));
            const double a0 = 1.0 + alpha;
            auto& q = bank[(size_t) h];
            q.b0 = 1.0 / a0;
            q.b1 = -2.0 * std::cos (w0) / a0;
            q.b2 = 1.0 / a0;
            q.a1 = -2.0 * std::cos (w0) / a0;
            q.a2 = (1.0 - alpha) / a0;
        }
    };
    design (bank50, 50.0);
    design (bank60, 60.0);

    dAbs.resize (3 * kFrame);
    dTmp.resize (3 * kFrame);
    reset();
}

void MusicRestorer::reset()
{
    dcBuf.fill (0.0f);
    dcFrames = 0;
    clicks = 0;
    for (auto* bank : { &bank50, &bank60 })
        for (auto& q : *bank)
            q.z1 = q.z2 = 0.0;
    humE50 = humE60 = 0.0;
    humMix = opts.dehum ? 1.0f : 0.0f;
    anaBuf.fill (0.0f);
    olaBuf.fill (0.0f);
    psd.fill (0.0);
    noise.fill (0.0);
    prevPow.fill (0.0);
    gainPrev.fill (1.0);
    gains.fill (1.0);
    minCur.fill (1e30);
    for (auto& s : subMins) s.fill (1e30);
    subIdx = subCount = subFilled = 0;
    hissFrames = 0;
    hissMix = 0.0;
    trackedFrames = 0;
}

void MusicRestorer::processFrame (const float* in, float* out)
{
    // 1) de-click with one frame of lookahead
    std::memcpy (dcBuf.data() + 2 * kFrame, in, sizeof (float) * kFrame);
    float mid[kFrame];
    declickFrame (mid);
    std::memmove (dcBuf.data(), dcBuf.data() + kFrame, sizeof (float) * 2 * kFrame);

    // 2) de-hum
    dehumFrame (mid);

    // 3) de-hiss
    dehissFrame (mid, out);
}

//==============================================================================
// Rebuilds x[start..end] from the surrounding audio with an autoregressive model
// (forward prediction from the left, backward prediction from the right, cross-faded).
// Falls back to Hermite interpolation when there is not enough clean context.
void MusicRestorer::repairGap (float* x, int n, int start, int end)
{
    constexpr int kOrder = 20;
    constexpr int kCtx = 384;
    const int gap = end - start + 1;
    const int leftLen = std::min (kCtx, start);
    const int rightLen = std::min (kCtx, n - end - 1);

    if (leftLen >= 3 * kOrder && rightLen >= kOrder + 4)
    {
        // autocorrelation of the (Hann-windowed) left and right context
        double r[kOrder + 1] = {};
        auto accumulate = [&] (const float* seg, int len) {
            double* w = arWin.data();
            for (int i = 0; i < len; ++i)
                w[i] = (double) seg[i] * (0.5 - 0.5 * std::cos (kTwoPi * (i + 0.5) / len));
            for (int lag = 0; lag <= kOrder; ++lag)
            {
                double acc = 0.0;
                for (int i = lag; i < len; ++i)
                    acc += w[i] * w[i - lag];
                r[lag] += acc;
            }
        };
        accumulate (x + start - leftLen, leftLen);
        accumulate (x + end + 1, rightLen);
        r[0] *= 1.0 + 1e-6;  // white-noise correction (numerical stability)
        r[0] += 1e-12;

        // Levinson-Durbin: a[0] = 1, prediction  x[t] = -sum a[i] x[t-i]
        double a[kOrder + 1] = { 1.0 };
        double err = r[0];
        bool ok = err > 0.0;
        for (int i = 1; i <= kOrder && ok; ++i)
        {
            double acc = r[i];
            for (int j = 1; j < i; ++j)
                acc += a[j] * r[i - j];
            const double k = -acc / err;
            double tmp[kOrder + 1];
            for (int j = 0; j <= i; ++j)
                tmp[j] = a[j];
            for (int j = 1; j < i; ++j)
                a[j] = tmp[j] + k * tmp[i - j];
            a[i] = k;
            err *= (1.0 - k * k);
            ok = err > 0.0 && std::abs (k) < 1.0;
        }

        if (ok)
        {
            std::vector<double>& fwd = gapFwd;
            std::vector<double>& bwd = gapBwd;
            fwd.assign ((size_t) gap, 0.0);
            bwd.assign ((size_t) gap, 0.0);
            auto sampleF = [&] (int t) -> double { return t >= start ? fwd[(size_t) (t - start)] : (double) x[t]; };
            auto sampleB = [&] (int t) -> double { return t <= end ? bwd[(size_t) (t - start)] : (double) x[t]; };
            for (int t = start; t <= end; ++t)
            {
                double pred = 0.0;
                for (int i = 1; i <= kOrder; ++i)
                    pred -= a[i] * sampleF (t - i);
                fwd[(size_t) (t - start)] = pred;
            }
            for (int t = end; t >= start; --t)
            {
                double pred = 0.0;
                for (int i = 1; i <= kOrder; ++i)
                    pred -= a[i] * sampleB (t + i);
                bwd[(size_t) (t - start)] = pred;
            }
            for (int k = 0; k < gap; ++k)
            {
                const double w = (double) (k + 1) / (double) (gap + 1);
                x[start + k] = (float) ((1.0 - w) * fwd[(size_t) k] + w * bwd[(size_t) k]);
            }
            return;
        }
    }

    // Hermite fallback
    const float p0 = x[start - 1], p1 = x[end + 1];
    const float m0 = x[start - 1] - x[start - 2];
    const float m1 = x[end + 2] - x[end + 1];
    const int L = gap + 1;
    for (int k = 1; k < L; ++k)
    {
        const float t = (float) k / (float) L;
        const float t2 = t * t, t3 = t2 * t;
        const float h00 = 2 * t3 - 3 * t2 + 1, h10 = t3 - 2 * t2 + t;
        const float h01 = -2 * t3 + 3 * t2, h11 = t3 - t2;
        x[start - 1 + k] = h00 * p0 + h10 * m0 * (float) L + h01 * p1 + h11 * m1 * (float) L;
    }
}

//==============================================================================
void MusicRestorer::declickFrame (float* frameOut)
{
    float* x = dcBuf.data();
    const int n = 3 * kFrame;

    if (opts.declick && dcFrames >= 2)
    {
        // 2nd difference emphasises impulsive damage over musical content
        dAbs[0] = dAbs[1] = 0.0f;
        for (int i = 2; i < n; ++i)
            dAbs[(size_t) i] = std::abs (x[i] - 2.0f * x[i - 1] + x[i - 2]);

        std::copy (dAbs.begin() + 2, dAbs.end(), dTmp.begin());
        const size_t m = (size_t) (n - 2);
        std::nth_element (dTmp.begin(), dTmp.begin() + (long) (m / 2), dTmp.begin() + (long) m);
        const float med = std::max (dTmp[m / 2], 1e-6f);
        const float thr = kClickThreshold * med;
        const float thrLow = 0.2f * thr;

        int i = kFrame;
        int repairsThisFrame = 0;
        while (i < 2 * kFrame && repairsThisFrame < kMaxRepairsPerFrame)
        {
            if (dAbs[(size_t) i] <= thr)
            {
                ++i;
                continue;
            }
            int start = i - kClickPadBefore;
            int end = i;
            int quiet = 0;
            int j = i + 1;
            while (j < n - 3 && quiet < 12 && (j - start) <= kClickMaxLen)
            {
                if (dAbs[(size_t) j] > thrLow) { end = j; quiet = 0; }
                else ++quiet;
                ++j;
            }
            // isolation test: a click is a short burst in otherwise "quiet" 2nd-difference
            // context; drum hits / plucks keep high-frequency energy afterwards.
            {
                const int coreEnd = end;
                float peak = 0.0f;
                for (int k = i; k <= coreEnd; ++k)
                    peak = std::max (peak, dAbs[(size_t) k]);
                auto ctxRms = [&] (int a, int b) {
                    a = std::max (a, 2);
                    b = std::min (b, n);
                    double acc = 0.0;
                    for (int k = a; k < b; ++k)
                        acc += (double) dAbs[(size_t) k] * dAbs[(size_t) k];
                    return b > a ? (float) std::sqrt (acc / (double) (b - a)) : 0.0f;
                };
                const float before = ctxRms (start - kIsoWindow, start);
                const float after = ctxRms (coreEnd + 1 + kClickPadAfter, coreEnd + 1 + kClickPadAfter + kIsoWindow);
                if (std::max (before, after) > kIsoRatio * peak)
                {
                    i = coreEnd + 1;
                    continue;
                }
            }
            end += kClickPadAfter;
            start = std::max (start, 2);
            end = std::min (end, n - 3);

            if (end - start > kClickMaxLen)
            {
                i = end + 1;  // too long: a genuine transient, leave it alone
                continue;
            }

            repairGap (x, n, start, end);
            ++repairsThisFrame;
            ++clicks;
            // refresh the detector around the repaired region
            for (int k = std::max (2, start); k < std::min (n, end + 3); ++k)
                dAbs[(size_t) k] = std::abs (x[k] - 2.0f * x[k - 1] + x[k - 2]);
            i = end + 1;
        }
    }
    if (dcFrames < 2)
        ++dcFrames;

    std::memcpy (frameOut, x + kFrame, sizeof (float) * kFrame);
}

//==============================================================================
void MusicRestorer::dehumFrame (float* x)
{
    const float target = opts.dehum ? 1.0f : 0.0f;
    double e50 = 0.0, e60 = 0.0;
    for (int i = 0; i < kFrame; ++i)
    {
        const double in = (double) x[i];
        double y50 = in, y60 = in;
        for (auto& q : bank50) y50 = q.tick (y50);
        for (auto& q : bank60) y60 = q.tick (y60);
        e50 += (in - y50) * (in - y50);
        e60 += (in - y60) * (in - y60);

        humMix += (target - humMix) * 0.0005f;  // ~40 ms
        const double y = humIs60 ? y60 : y50;
        x[i] = (float) (in + (double) humMix * (y - in));
    }
    // mains detection (time constant ~3 s)
    humE50 = 0.997 * humE50 + e50;
    humE60 = 0.997 * humE60 + e60;
    if (! humIs60 && humE60 > humE50 * 1.5) humIs60 = true;
    else if (humIs60 && humE50 > humE60 * 1.5) humIs60 = false;
}

//==============================================================================
void MusicRestorer::fft (bool inverse)
{
    auto& a = fftBuf;
    for (int i = 0; i < kFft; ++i)
        if (i < bitrev[(size_t) i])
            std::swap (a[(size_t) i], a[(size_t) bitrev[(size_t) i]]);
    for (int len = 2; len <= kFft; len <<= 1)
    {
        const int half = len >> 1;
        const int step = kFft / len;
        for (int i = 0; i < kFft; i += len)
            for (int j = 0; j < half; ++j)
            {
                auto w = twiddle[(size_t) (j * step)];
                if (inverse) w = std::conj (w);
                const auto u = a[(size_t) (i + j)];
                const auto v = a[(size_t) (i + j + half)] * w;
                a[(size_t) (i + j)] = u + v;
                a[(size_t) (i + j + half)] = u - v;
            }
    }
}

void MusicRestorer::dehissFrame (const float* in, float* out)
{
    std::memmove (anaBuf.data(), anaBuf.data() + kFrame, sizeof (float) * (kWin - kFrame));
    std::memcpy (anaBuf.data() + (kWin - kFrame), in, sizeof (float) * kFrame);

    for (int i = 0; i < kWin; ++i)
        fftBuf[(size_t) i] = { (double) (anaBuf[(size_t) i] * window[(size_t) i]), 0.0 };
    for (int i = kWin; i < kFft; ++i)
        fftBuf[(size_t) i] = { 0.0, 0.0 };
    fft (false);

    const double beta = opts.strong ? 2.0 : 1.0;
    const double gMin = opts.strong ? 0.02 : 0.05;
    const bool trusted = trackedFrames >= kHissWarmup;
    ++hissFrames;

    // Digital silence (track start, pauses) and the first frames (window not yet full)
    // must not pull the noise floor to zero.
    double framePow = 0.0;
    for (int k = 0; k < kBins; ++k)
        framePow += std::norm (fftBuf[(size_t) k]);
    const bool track = hissFrames > 3 && framePow > 1e-9;
    if (track)
    {
        for (int k = 0; k < kBins; ++k)
        {
            const double pw = std::norm (fftBuf[(size_t) k]);
            psd[(size_t) k] = trackedFrames == 0 ? pw : kPsdSmooth * psd[(size_t) k] + (1.0 - kPsdSmooth) * pw;
            minCur[(size_t) k] = std::min (minCur[(size_t) k], psd[(size_t) k]);
        }
        ++trackedFrames;
    }
    if (track && ++subCount >= kSubLen)
    {
        subMins[(size_t) subIdx] = minCur;
        subIdx = (subIdx + 1) % kSub;
        subFilled = std::min (subFilled + 1, kSub);
        minCur = psd;
        subCount = 0;
    }

    for (int k = 0; k < kBins; ++k)
    {
        double pmin = minCur[(size_t) k];
        for (int s = 0; s < subFilled; ++s)
            pmin = std::min (pmin, subMins[(size_t) s][(size_t) k]);
        rawNoise[(size_t) k] = pmin;
    }
    // Hiss / surface noise is smooth across frequency, sustained musical notes are narrow
    // peaks: a running median across frequency keeps the floor and rejects the notes.
    for (int k = 0; k < kBins; ++k)
    {
        const int lo = std::max (0, k - kMedianHalf), hi = std::min (kBins - 1, k + kMedianHalf);
        const int cnt = hi - lo + 1;
        std::copy (rawNoise.begin() + lo, rawNoise.begin() + hi + 1, medTmp.begin());
        std::nth_element (medTmp.begin(), medTmp.begin() + cnt / 2, medTmp.begin() + cnt);
        noise[(size_t) k] = kMinBias * std::min (rawNoise[(size_t) k], medTmp[(size_t) (cnt / 2)]);
    }

    for (int k = 0; k < kBins; ++k)
    {
        const double pw = std::norm (fftBuf[(size_t) k]);
        const double lam = std::max (beta * noise[(size_t) k], 1e-20);
        const double gamma = pw / lam;
        const double xi = kDecisionDirected * gainPrev[(size_t) k] * gainPrev[(size_t) k] * prevPow[(size_t) k] / lam
                          + (1.0 - kDecisionDirected) * std::max (gamma - 1.0, 0.0);
        gains[(size_t) k] = std::max (gMin, xi / (1.0 + xi));
        prevPow[(size_t) k] = pw;
    }
    // light smoothing across frequency (limits "musical noise")
    {
        double prev = gains[0];
        for (int k = 1; k < kBins - 1; ++k)
        {
            const double cur = gains[(size_t) k];
            gains[(size_t) k] = 0.25 * prev + 0.5 * cur + 0.25 * gains[(size_t) k + 1];
            prev = cur;
        }
    }
    gainPrev = gains;

    // apply (fade in after warm-up, fade with the DE-HISS switch)
    static_assert (kBins == kFft / 2 + 1, "bins");
    const double mixTarget = (opts.dehiss && trusted) ? 1.0 : 0.0;
    for (int k = 0; k < kBins; ++k)
    {
        const double g = 1.0 + hissMix * (gains[(size_t) k] - 1.0);
        fftBuf[(size_t) k] *= g;
        if (k > 0 && k < kFft / 2)
            fftBuf[(size_t) (kFft - k)] *= g;
    }
    hissMix += (mixTarget - hissMix) * 0.15;
    if (std::abs (hissMix - mixTarget) < 1e-4)
        hissMix = mixTarget;

    fft (true);

    const double norm = 1.0 / ((double) kFft * 1.5);  // 1.5 = sqrt-Hann^2 overlap sum at hop N/3
    for (int i = 0; i < kWin; ++i)
        olaBuf[(size_t) i] += (float) (fftBuf[(size_t) i].real() * norm * (double) window[(size_t) i]);

    std::memcpy (out, olaBuf.data(), sizeof (float) * kFrame);
    std::memmove (olaBuf.data(), olaBuf.data() + kFrame, sizeof (float) * (kWin - kFrame));
    std::fill (olaBuf.begin() + (kWin - kFrame), olaBuf.end(), 0.0f);
}

} // namespace dnox
