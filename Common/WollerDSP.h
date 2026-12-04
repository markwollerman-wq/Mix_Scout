// Small DSP building blocks shared by MIX Scout and MIX Command.
#pragma once
#include <cmath>
#include <complex>
#include <algorithm>
#include "WollerLink.h"

namespace woller
{
constexpr double kPi = 3.14159265358979323846;

inline const float* bandCentres()
{
    static const float c[kNumBands] = { 20, 25, 31.5f, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630,
                                        800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000,
                                        12500, 16000, 20000 };
    return c;
}

inline int zoneOfBand (int b)
{
    if (b <= 4)  return 0;   // Sub      20-50 (to 60 Hz)
    if (b <= 11) return 1;   // Low      63-250
    if (b <= 16) return 2;   // Low-mid  315-800
    if (b <= 21) return 3;   // Mid      1k-2.5k
    if (b <= 24) return 4;   // Presence 3.15k-5k
    return 5;                // Air      6.3k-20k
}

inline float dbToPow (float db) { return std::pow (10.0f, db * 0.1f); }
inline float powToDb (double p)  { return (float) (10.0 * std::log10 (std::max (p, 1.0e-12))); }

// ---------------------------------------------------------------------------
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;

    inline float process (float x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    void reset() noexcept { z1 = z2 = 0; }

    void setNormalised (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }

    void setIdentity() { b0 = 1; b1 = b2 = a1 = a2 = 0; }

    // RBJ cookbook filters
    void set (int type, double fs, double f, double gainDb, double q)
    {
        f = std::clamp (f, 10.0, fs * 0.45);
        q = std::clamp (q, 0.1, 18.0);
        const double w0 = 2.0 * kPi * f / fs, cs = std::cos (w0), sn = std::sin (w0);
        const double alpha = sn / (2.0 * q);
        const double A = std::pow (10.0, gainDb / 40.0), sA = std::sqrt (A);
        switch (type)
        {
            case EqBell:
                setNormalised (1 + alpha * A, -2 * cs, 1 - alpha * A, 1 + alpha / A, -2 * cs, 1 - alpha / A); break;
            case EqLowShelf:
                setNormalised (A * ((A + 1) - (A - 1) * cs + 2 * sA * alpha), 2 * A * ((A - 1) - (A + 1) * cs),
                               A * ((A + 1) - (A - 1) * cs - 2 * sA * alpha), (A + 1) + (A - 1) * cs + 2 * sA * alpha,
                               -2 * ((A - 1) + (A + 1) * cs), (A + 1) + (A - 1) * cs - 2 * sA * alpha); break;
            case EqHighShelf:
                setNormalised (A * ((A + 1) + (A - 1) * cs + 2 * sA * alpha), -2 * A * ((A - 1) + (A + 1) * cs),
                               A * ((A + 1) + (A - 1) * cs - 2 * sA * alpha), (A + 1) - (A - 1) * cs + 2 * sA * alpha,
                               2 * ((A - 1) - (A + 1) * cs), (A + 1) - (A - 1) * cs - 2 * sA * alpha); break;
            case EqLowCut:   // high-pass
                setNormalised ((1 + cs) / 2, -(1 + cs), (1 + cs) / 2, 1 + alpha, -2 * cs, 1 - alpha); break;
            case EqHighCut:  // low-pass
                setNormalised ((1 - cs) / 2, 1 - cs, (1 - cs) / 2, 1 + alpha, -2 * cs, 1 - alpha); break;
            default: setIdentity(); break;
        }
    }

    double magnitudeAt (double f, double fs) const
    {
        const std::complex<double> z = std::polar (1.0, -2.0 * kPi * f / fs);
        const auto num = b0 + b1 * z + b2 * z * z;
        const auto den = 1.0 + a1 * z + a2 * z * z;
        return std::abs (num / den);
    }
};

// Butterworth 4th-order Q values, used for 24 dB/oct cuts and the mono-below crossover
constexpr double kBW4q1 = 0.5411961, kBW4q2 = 1.3065630;

// Response of one EQ band in dB at frequency f (cuts are 24 dB/oct = two stages).
inline float bandResponseDb (const EqBand& b, double f, double fs = 48000.0)
{
    if (! b.on || b.type == EqOff) return 0.0f;
    if (b.type == EqLowCut || b.type == EqHighCut)
    {
        Biquad s1, s2;
        s1.set (b.type, fs, b.freqHz, 0, kBW4q1);
        s2.set (b.type, fs, b.freqHz, 0, kBW4q2);
        return (float) (20.0 * std::log10 (std::max (1e-9, s1.magnitudeAt (f, fs) * s2.magnitudeAt (f, fs))));
    }
    Biquad s;
    s.set (b.type, fs, b.freqHz, b.gainDb, b.q);
    return (float) (20.0 * std::log10 (std::max (1e-9, s.magnitudeAt (f, fs))));
}

inline float fixResponseDb (const FixData& fx, double f, float amount = 1.0f)
{
    float db = fx.trimDb * amount;
    for (auto b : fx.bands)
    {
        if (b.type == EqBell || b.type == EqLowShelf || b.type == EqHighShelf) b.gainDb *= amount;
        else if (amount <= 0.0f) b.on = 0;
        db += bandResponseDb (b, f);
    }
    return db;
}

// ---------------------------------------------------------------------------
// ITU-R BS.1770 K-weighting (two stages), valid for any sample rate
struct KWeighting
{
    Biquad shelf, hp;
    void prepare (double fs)
    {
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf.b0 = (Vh + Vb * K / Q + K * K) / a0; shelf.b1 = 2.0 * (K * K - Vh) / a0;
            shelf.b2 = (Vh - Vb * K / Q + K * K) / a0; shelf.a1 = 2.0 * (K * K - 1.0) / a0;
            shelf.a2 = (1.0 - K / Q + K * K) / a0;
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (kPi * f0 / fs), d = 1.0 + K / Q + K * K;
            hp.b0 = 1.0; hp.b1 = -2.0; hp.b2 = 1.0;
            hp.a1 = 2.0 * (K * K - 1.0) / d; hp.a2 = (1.0 - K / Q + K * K) / d;
        }
        shelf.reset(); hp.reset();
    }
    inline float process (float x) noexcept { return hp.process (shelf.process (x)); }
};

inline void copyName (char (&dst)[32], const char* src)
{
    std::memset (dst, 0, sizeof (dst));
    if (src) std::strncpy (dst, src, sizeof (dst) - 1);
}
} // namespace woller
