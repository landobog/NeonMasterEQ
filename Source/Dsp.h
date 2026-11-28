#pragma once

// Pure DSP helpers (no JUCE dependency): filter design, response evaluation, biquad.
// All filter math runs in double precision, which matters for low-frequency
// shelves and high-order cut filters at mastering sample rates.

#include <algorithm>
#include <array>
#include <cmath>

namespace neon
{
constexpr int kNumBands = 8;
constexpr int kMaxCutStages = 6;
constexpr double kPi = 3.14159265358979323846;

enum BandType { Bell = 0, LowShelf, HighShelf, Notch, BandPass, NumBandTypes };
enum BandMode { Stereo = 0, Mid, Side, Left, Right, NumBandModes };

inline bool typeHasGain (int t) { return t == Bell || t == LowShelf || t == HighShelf; }

// Slope index -> filter order (6, 12, 24, 36, 48, 72 dB/oct)
inline int cutOrderForSlopeIndex (int idx)
{
    static const int orders[] = { 1, 2, 4, 6, 8, 12 };
    return orders[std::clamp (idx, 0, 5)];
}

struct Coeffs
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

inline Coeffs normalised (double b0, double b1, double b2, double a0, double a1, double a2)
{
    const double inv = 1.0 / a0;
    return { b0 * inv, b1 * inv, b2 * inv, a1 * inv, a2 * inv };
}

// RBJ cookbook filters
inline Coeffs makeBand (int type, double fs, double freq, double q, double gainDb)
{
    freq = std::clamp (freq, 10.0, fs * 0.49);
    q = std::clamp (q, 0.05, 40.0);

    const double w0 = 2.0 * kPi * freq / fs;
    const double cw = std::cos (w0);
    const double sw = std::sin (w0);
    const double alpha = sw / (2.0 * q);
    const double A = std::pow (10.0, gainDb / 40.0);
    const double sqA2alpha = 2.0 * std::sqrt (A) * alpha;

    switch (type)
    {
        case Bell:
            return normalised (1.0 + alpha * A, -2.0 * cw, 1.0 - alpha * A,
                               1.0 + alpha / A, -2.0 * cw, 1.0 - alpha / A);

        case LowShelf:
            return normalised (A * ((A + 1.0) - (A - 1.0) * cw + sqA2alpha),
                               2.0 * A * ((A - 1.0) - (A + 1.0) * cw),
                               A * ((A + 1.0) - (A - 1.0) * cw - sqA2alpha),
                               (A + 1.0) + (A - 1.0) * cw + sqA2alpha,
                               -2.0 * ((A - 1.0) + (A + 1.0) * cw),
                               (A + 1.0) + (A - 1.0) * cw - sqA2alpha);

        case HighShelf:
            return normalised (A * ((A + 1.0) + (A - 1.0) * cw + sqA2alpha),
                               -2.0 * A * ((A - 1.0) + (A + 1.0) * cw),
                               A * ((A + 1.0) + (A - 1.0) * cw - sqA2alpha),
                               (A + 1.0) - (A - 1.0) * cw + sqA2alpha,
                               2.0 * ((A - 1.0) - (A + 1.0) * cw),
                               (A + 1.0) - (A - 1.0) * cw - sqA2alpha);

        case Notch:
            return normalised (1.0, -2.0 * cw, 1.0, 1.0 + alpha, -2.0 * cw, 1.0 - alpha);

        case BandPass:
            return normalised (alpha, 0.0, -alpha, 1.0 + alpha, -2.0 * cw, 1.0 - alpha);

        default:
            return {};
    }
}

struct CutCoeffs
{
    int stages = 0;
    std::array<Coeffs, kMaxCutStages> c {};
};

// Butterworth high-pass / low-pass of the given order, as cascaded sections.
inline CutCoeffs makeCut (bool high, double fs, double freq, int order)
{
    CutCoeffs out;
    freq = std::clamp (freq, 5.0, fs * 0.49);
    const double w0 = 2.0 * kPi * freq / fs;

    if (order <= 1)
    {
        const double K = std::tan (w0 * 0.5);
        const double n = 1.0 / (1.0 + K);
        Coeffs c;
        c.b0 = high ? n : K * n;
        c.b1 = high ? -n : K * n;
        c.a1 = (K - 1.0) * n;
        out.c[0] = c;
        out.stages = 1;
        return out;
    }

    const int pairs = std::min (order / 2, kMaxCutStages);
    const double cw = std::cos (w0);
    const double sw = std::sin (w0);

    for (int k = 1; k <= pairs; ++k)
    {
        const double q = 1.0 / (2.0 * std::sin ((2.0 * k - 1.0) * kPi / (2.0 * order)));
        const double alpha = sw / (2.0 * q);
        const double b0 = high ? (1.0 + cw) * 0.5 : (1.0 - cw) * 0.5;
        const double b1 = high ? -(1.0 + cw) : (1.0 - cw);
        out.c[(size_t) (k - 1)] = normalised (b0, b1, b0, 1.0 + alpha, -2.0 * cw, 1.0 - alpha);
    }

    out.stages = pairs;
    return out;
}

// |H(e^jw)|^2 given cos(w) and cos(2w)
inline double magnitudeSq (const Coeffs& c, double cw, double c2w)
{
    const double num = c.b0 * c.b0 + c.b1 * c.b1 + c.b2 * c.b2
                       + 2.0 * (c.b0 * c.b1 + c.b1 * c.b2) * cw + 2.0 * c.b0 * c.b2 * c2w;
    const double den = 1.0 + c.a1 * c.a1 + c.a2 * c.a2
                       + 2.0 * (c.a1 + c.a1 * c.a2) * cw + 2.0 * c.a2 * c2w;
    return num / std::max (den, 1.0e-30);
}

// Transposed direct form II
struct Biquad
{
    Coeffs c;
    double z1 = 0.0, z2 = 0.0;

    inline double process (double x) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }

    void reset() noexcept { z1 = z2 = 0.0; }
};

// --- Anti-aliased nonlinearities (first-order antiderivative anti-aliasing, zero latency) ---
// ADAA averages across one sample, which would low-pass the linear part of the signal.
// The processor therefore only uses the ADAA result for the *nonlinear residual* and adds it
// to the un-delayed linear signal, so quiet material passes through unchanged.
inline double logCosh (double x)
{
    x = std::abs (x);
    return x + std::log1p (std::exp (-2.0 * x)) - 0.69314718055994531;
}

inline double clipAntiderivative (double x)
{
    const double a = std::abs (x);
    return a <= 1.0 ? 0.5 * x * x : a - 0.5;
}

struct AdaaClip
{
    double x1 = 0.0;

    // Hard clip to +-1 with 1st-order ADAA
    inline double process (double x) noexcept
    {
        const double dx = x - x1;
        const double y = std::abs (dx) < 1.0e-6 ? std::clamp (0.5 * (x + x1), -1.0, 1.0)
                                               : (clipAntiderivative (x) - clipAntiderivative (x1)) / dx;
        x1 = x;
        return y;
    }
};

} // namespace neon
