// Alpha D-NOX - streaming band-limited resampler (windowed-sinc, Kaiser window).
//
// Converts an arbitrary integer sample rate to another one, sample by sample, with
// an exact rational time grid (no drift) and zero phase: output sample k represents
// the input signal at time k / fsOut. The resampler only emits an output sample once
// all input samples under its kernel are available; that "hold-back" time is
// reported by holdbackSeconds() and is compensated by the engine's FIFO.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <vector>

namespace dnox
{

constexpr double kPi = 3.14159265358979323846;

class Resampler
{
public:
    static constexpr int kZeroCrossings = 32;     // kernel half-width in zero crossings
    static constexpr int kTableOversample = 512;  // kernel table resolution
    static constexpr double kKaiserBeta = 9.0;    // ~90 dB stop-band
    static constexpr double kCutoff = 0.90;       // fraction of the lower Nyquist

    void prepare (int fsIn, int fsOut)
    {
        const int64_t g = std::gcd ((int64_t) fsIn, (int64_t) fsOut);
        p = fsIn / g;   // input samples advanced per output sample = p / q
        q = fsOut / g;

        const double fc = 0.5 * (double) std::min (fsIn, fsOut) * kCutoff;
        uScale = 2.0 * fc / (double) fsIn;               // input-sample distance -> kernel units
        halfWidthIn = (double) kZeroCrossings / uScale;  // kernel half-width in input samples
        holdback = halfWidthIn / (double) fsIn;

        buildTable();

        int size = 1;
        while (size < (int) (2.0 * halfWidthIn) + 8)
            size <<= 1;
        history.assign ((size_t) size, 0.0f);
        mask = size - 1;
        reset();
    }

    void reset()
    {
        std::fill (history.begin(), history.end(), 0.0f);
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
        history[(size_t) (inCount & mask)] = x;
        ++inCount;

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
                if (n < 0)
                    continue;
                const double u = std::abs (pos - (double) n) * uScale;
                acc += (double) history[(size_t) (n & mask)] * kernel (u);
            }
            emit ((float) (acc * uScale));

            posFrac += p;
            posInt += posFrac / q;
            posFrac %= q;
        }
    }

private:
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
    std::vector<float> history;
    int64_t mask = 0;
    int64_t p = 1, q = 1;
    int64_t inCount = 0, posInt = 0, posFrac = 0;
    double uScale = 1.0, halfWidthIn = 0.0, holdback = 0.0;
};

} // namespace dnox
