// Alpha D-NOX - 5-band Linkwitz-Riley (LR4) crossover with all-pass phase compensation.
//
// Bands sum to an all-pass (flat magnitude). The engine applies the identical all-pass
// chain to the dry signal, so with equal band amounts the multiband result matches the
// broadband result (up to that common, inaudible all-pass phase).
#pragma once

#include <array>
#include <cmath>

namespace dnox
{

/** Cytomic/TPT state-variable filter, Butterworth Q. Safe under modulation. */
struct Svf
{
    double a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    static constexpr double k = 1.4142135623730951; // 1/Q, Q = 0.7071

    void setCutoff (double fc, double fs) noexcept
    {
        const double g = std::tan (3.14159265358979323846 * fc / fs);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() noexcept { ic1 = ic2 = 0; }

    struct Out { double lp, bp, hp; };

    inline Out tick (double x) noexcept
    {
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return { v2, v1, x - k * v1 - v2 };
    }
    /** 2nd-order all-pass equal to LR4 LP + LR4 HP at the same frequency. */
    inline double allpass (double x) noexcept
    {
        const auto o = tick (x);
        return x - 2.0 * k * o.bp;
    }
};

/** One LR4 split point: low = LP(LP(x)), high = HP(HP(x)), plus matching all-passes. */
struct Lr4Split
{
    Svf first, lp2, hp2;
    void setCutoff (double fc, double fs) noexcept
    {
        first.setCutoff (fc, fs);
        lp2.setCutoff (fc, fs);
        hp2.setCutoff (fc, fs);
    }
    void reset() noexcept { first.reset(); lp2.reset(); hp2.reset(); }
    inline void process (double x, double& lo, double& hi) noexcept
    {
        const auto o = first.tick (x);
        lo = lp2.tick (o.lp).lp;
        hi = hp2.tick (o.hp).hp;
    }
};

class Crossover5
{
public:
    static constexpr int kBands = 5;
    static constexpr int kSplits = 4;

    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : splits) s.reset();
        for (auto& a : apBand0) a.reset();
        for (auto& a : apBand1) a.reset();
        apBand2.reset();
        for (auto& a : apDry) a.reset();
    }

    void setFrequencies (const float* hz) noexcept
    {
        for (int i = 0; i < kSplits; ++i)
        {
            const double f = std::fmin (std::fmax ((double) hz[i], 20.0), fs * 0.45);
            splits[(size_t) i].setCutoff (f, fs);
            apDry[(size_t) i].setCutoff (f, fs);
        }
        // band 0 needs AP(f2) AP(f3) AP(f4); band 1 needs AP(f3) AP(f4); band 2 needs AP(f4)
        for (int i = 0; i < 3; ++i)
            apBand0[(size_t) i].setCutoff (std::fmin (std::fmax ((double) hz[i + 1], 20.0), fs * 0.45), fs);
        for (int i = 0; i < 2; ++i)
            apBand1[(size_t) i].setCutoff (std::fmin (std::fmax ((double) hz[i + 2], 20.0), fs * 0.45), fs);
        apBand2.setCutoff (std::fmin (std::fmax ((double) hz[3], 20.0), fs * 0.45), fs);
    }

    /** Splits x into 5 phase-coherent bands. */
    inline void split (double x, double* bands) noexcept
    {
        double lo, hi1, hi2, hi3;
        splits[0].process (x, lo, hi1);
        double b0 = lo;
        for (auto& a : apBand0) b0 = a.allpass (b0);
        bands[0] = b0;

        splits[1].process (hi1, lo, hi2);
        double b1 = lo;
        for (auto& a : apBand1) b1 = a.allpass (b1);
        bands[1] = b1;

        splits[2].process (hi2, lo, hi3);
        bands[2] = apBand2.allpass (lo);

        splits[3].process (hi3, bands[3], bands[4]);
    }

    /** The all-pass that the 5 bands sum to (to keep the dry path phase-aligned). */
    inline double allpassDry (double x) noexcept
    {
        for (auto& a : apDry) x = a.allpass (x);
        return x;
    }

private:
    double fs = 48000.0;
    std::array<Lr4Split, kSplits> splits;
    std::array<Svf, 3> apBand0;
    std::array<Svf, 2> apBand1;
    Svf apBand2;
    std::array<Svf, kSplits> apDry;
};

} // namespace dnox
