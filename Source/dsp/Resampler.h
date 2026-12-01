// Alpha D-NOX - streaming band-limited resampler (windowed-sinc, Kaiser window).
//
// Converts an arbitrary integer sample rate to another one, sample by sample, with
// an exact rational time grid (no drift) and zero phase: output sample k represents
// the input signal at time k / fsOut. The resampler only emits an output sample once
// all input samples under its kernel are available; that "hold-back" time is
// reported by holdbackSeconds() and is compensated by the engine's FIFO.
//
// Fast path: for the usual rate pairs the kernel is precomputed per phase (polyphase
// table, float) and applied as a contiguous dot product. Unusual rate pairs whose
// table would be too large fall back to on-the-fly kernel evaluation.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numeric>
#include <vector>

namespace dnox
{

constexpr double kPi = 3.14159265358979323846;

class Resampler
{
public:
    static constexpr int kZeroCrossings = 32;     // kernel half-width in zero crossings
    static constexpr int kTableOversample = 512;  // kernel table resolution (slow path)
    static constexpr double kKaiserBeta = 9.0;    // ~90 dB stop-band
    static constexpr double kCutoff = 0.90;       // fraction of the lower Nyquist
    static constexpr size_t kMaxPolyphaseFloats = 3u * 1024u * 1024u;

    void prepare (int fsIn, int fsOut)
    {
        const int64_t g = std::gcd ((int64_t) fsIn, (int64_t) fsOut);
        p = fsIn / g;   // input samples advanced per output sample = p / q
        q = fsOut / g;

        const double fc = 0.5 * (double) std::min (fsIn, fsOut) * kCutoff;
        uScale = 2.0 * fc / (double) fsIn;               // input-sample distance -> kernel units
        halfWidthIn = (double) kZeroCrossings / uScale;  // kernel half-width in input samples

        buildTable();

        polyTaps = (int) std::ceil (2.0 * halfWidthIn) + 2;
        poly.clear();
        polyFirst.clear();
        usePoly = (size_t) q * (size_t) polyTaps <= kMaxPolyphaseFloats;
        if (usePoly)
        {
            poly.assign ((size_t) q * (size_t) polyTaps, 0.0f);
            polyFirst.resize ((size_t) q);
            for (int64_t ph = 0; ph < q; ++ph)
            {
                const double frac = (double) ph / (double) q;
                const int64_t first = (int64_t) std::ceil (frac - halfWidthIn);
                polyFirst[(size_t) ph] = (int) first;
                for (int j = 0; j < polyTaps; ++j)
                {
                    const double d = std::abs (frac - (double) (first + j));
                    poly[(size_t) ph * (size_t) polyTaps + (size_t) j] = (float) (kernel (d * uScale) * uScale);
                }
            }
        }
        // the padded tap count may look up to two samples further ahead
        holdback = (halfWidthIn + 2.0) / (double) fsIn;

        hist.assign ((size_t) (std::max (8192, 8 * polyTaps) + polyTaps + 8), 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (hist.begin(), hist.end(), 0.0f);
        // `polyTaps` zeros count as already received before time 0
        histBase = -(int64_t) polyTaps;
        histFill = polyTaps;
        inCount = 0;
        posInt = 0;
        posFrac = 0;
    }

    /** Time (seconds) the resampler must wait for future input before emitting. */
    double holdbackSeconds() const noexcept { return holdback; }

    /** Pushes one input sample; calls emit(float) for every output sample that becomes available. */
    template <typename Emit>
    inline void push (float x, Emit&& emit)
    {
        if (histFill >= (int) hist.size())
            compact();
        hist[(size_t) histFill++] = x;
        ++inCount;

        if (usePoly)
        {
            for (;;)
            {
                const int64_t first = posInt + polyFirst[(size_t) posFrac];
                if (first + polyTaps > inCount)
                    break;
                const float* h = poly.data() + (size_t) posFrac * (size_t) polyTaps;
                const float* s = hist.data() + (first - histBase);
                float a0 = 0, a1 = 0, a2 = 0, a3 = 0;
                int j = 0;
                for (; j + 4 <= polyTaps; j += 4)
                {
                    a0 += h[j] * s[j];
                    a1 += h[j + 1] * s[j + 1];
                    a2 += h[j + 2] * s[j + 2];
                    a3 += h[j + 3] * s[j + 3];
                }
                for (; j < polyTaps; ++j)
                    a0 += h[j] * s[j];
                emit ((a0 + a1) + (a2 + a3));
                advance();
            }
            return;
        }

        for (;;)
        {
            const double pos = (double) posInt + (double) posFrac / (double) q;
            const int64_t last = (int64_t) std::floor (pos + halfWidthIn);
            if (last >= inCount)
                break;
            const int64_t first = (int64_t) std::ceil (pos - halfWidthIn);
            double acc = 0.0;
            for (int64_t n = first; n <= last; ++n)
            {
                if (n < histBase)
                    continue;
                const double u = std::abs (pos - (double) n) * uScale;
                acc += (double) hist[(size_t) (n - histBase)] * kernel (u);
            }
            emit ((float) (acc * uScale));
            advance();
        }
    }

private:
    inline void advance() noexcept
    {
        posFrac += p;
        posInt += posFrac / q;
        posFrac %= q;
    }

    /** keeps only the most recent samples the kernel can still need */
    void compact()
    {
        const int keep = std::min (histFill, 2 * polyTaps + 8);
        const int from = histFill - keep;
        std::memmove (hist.data(), hist.data() + from, sizeof (float) * (size_t) keep);
        histBase += from;
        histFill = keep;
    }

    static double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        const double y = x * x * 0.25;
        for (int k = 1; k < 64; ++k)
        {
            term *= y / ((double) k * (double) k);
            sum += term;
            if (term < sum * 1e-12)
                break;
        }
        return sum;
    }

    void buildTable()
    {
        const int n = kZeroCrossings * kTableOversample + 2;
        table.resize ((size_t) n);
        const double i0b = besselI0 (kKaiserBeta);
        for (int i = 0; i < n; ++i)
        {
            const double u = (double) i / (double) kTableOversample;
            const double s = (i == 0) ? 1.0 : std::sin (kPi * u) / (kPi * u);
            const double r = u / (double) kZeroCrossings;
            const double w = (r >= 1.0) ? 0.0 : besselI0 (kKaiserBeta * std::sqrt (1.0 - r * r)) / i0b;
            table[(size_t) i] = s * w;
        }
    }

    inline double kernel (double u) const noexcept
    {
        const double f = u * (double) kTableOversample;
        const int i = (int) f;
        if (i >= (int) table.size() - 1)
            return 0.0;
        const double t = f - (double) i;
        return table[(size_t) i] + t * (table[(size_t) i + 1] - table[(size_t) i]);
    }

    std::vector<double> table;
    std::vector<float> poly;
    std::vector<int> polyFirst;
    int polyTaps = 0;
    bool usePoly = false;

    std::vector<float> hist;
    int64_t histBase = 0;  // absolute input index of hist[0]
    int histFill = 0;
    int64_t p = 1, q = 1;
    int64_t inCount = 0, posInt = 0, posFrac = 0;
    double uScale = 1.0, halfWidthIn = 0.0, holdback = 0.0;
};

} // namespace dnox
