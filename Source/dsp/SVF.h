// Narrator Suite - state variable filters (Andrew Simper / Cytomic linear trapezoidal SVF)
// The digital filter is an exact bilinear transform of the analog prototype, so the
// magnitude response used for drawing is computed from the very same coefficients
// that are used for processing.
#pragma once

#include <cmath>
#include <complex>
#include <algorithm>
#include <array>

namespace ns
{
constexpr double kPi = 3.14159265358979323846;

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g, float floorDb = -150.0f) noexcept
{
    return g > 0.0f ? std::max (floorDb, 20.0f * std::log10 (g)) : floorDb;
}

enum class FilterType : int
{
    Bell = 0,
    LowShelf,
    HighShelf,
    LowCut,
    HighCut,
    Notch,
    BandPass   // unity-peak band pass (used for listening / detection)
};

inline bool typeHasGain (FilterType t) noexcept
{
    return t == FilterType::Bell || t == FilterType::LowShelf || t == FilterType::HighShelf;
}

inline bool typeIsCut (FilterType t) noexcept
{
    return t == FilterType::LowCut || t == FilterType::HighCut;
}

//==============================================================================
/** Coefficients of one 2nd-order SVF section.  out = m0*v0 + m1*band + m2*low */
struct SVFCoeffs
{
    float g = 0.0f, k = 1.0f, m0 = 1.0f, m1 = 0.0f, m2 = 0.0f;
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f;

    void finish() noexcept
    {
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    static SVFCoeffs identity() noexcept
    {
        SVFCoeffs c;
        c.g = 0.0f; c.k = 1.0f; c.m0 = 1.0f; c.m1 = 0.0f; c.m2 = 0.0f;
        c.finish();
        return c;
    }

    /** Linear interpolation between two coefficient sets (safe for the SVF topology). */
    static SVFCoeffs lerp (const SVFCoeffs& a, const SVFCoeffs& b, float t) noexcept
    {
        SVFCoeffs c;
        c.g  = a.g  + (b.g  - a.g)  * t;
        c.k  = a.k  + (b.k  - a.k)  * t;
        c.m0 = a.m0 + (b.m0 - a.m0) * t;
        c.m1 = a.m1 + (b.m1 - a.m1) * t;
        c.m2 = a.m2 + (b.m2 - a.m2) * t;
        c.a1 = a.a1 + (b.a1 - a.a1) * t;
        c.a2 = a.a2 + (b.a2 - a.a2) * t;
        c.a3 = a.a3 + (b.a3 - a.a3) * t;
        return c;
    }
};

inline double clampFreq (double fc, double fs) noexcept
{
    return std::clamp (fc, 5.0, fs * 0.4925);
}

/** Designs one 2nd-order section.  For LowCut/HighCut this designs a single 12 dB/oct
    section with the given Q (cascades are built by the caller). */
inline SVFCoeffs designSVF (FilterType type, double fc, double q, double gainDb, double fs) noexcept
{
    SVFCoeffs c;
    fc = clampFreq (fc, fs);
    q = std::max (0.025, q);
    const double g0 = std::tan (kPi * fc / fs);
    const double A = std::pow (10.0, gainDb / 40.0);

    switch (type)
    {
        case FilterType::Bell:
        {
            const double k = 1.0 / (q * A);
            c.g = (float) g0; c.k = (float) k;
            c.m0 = 1.0f; c.m1 = (float) (k * (A * A - 1.0)); c.m2 = 0.0f;
            break;
        }
        case FilterType::LowShelf:
        {
            const double k = 1.0 / q;
            c.g = (float) (g0 / std::sqrt (A)); c.k = (float) k;
            c.m0 = 1.0f; c.m1 = (float) (k * (A - 1.0)); c.m2 = (float) (A * A - 1.0);
            break;
        }
        case FilterType::HighShelf:
        {
            const double k = 1.0 / q;
            c.g = (float) (g0 * std::sqrt (A)); c.k = (float) k;
            c.m0 = (float) (A * A); c.m1 = (float) (k * (1.0 - A) * A); c.m2 = (float) (1.0 - A * A);
            break;
        }
        case FilterType::LowCut: // high pass
        {
            const double k = 1.0 / q;
            c.g = (float) g0; c.k = (float) k;
            c.m0 = 1.0f; c.m1 = (float) -k; c.m2 = -1.0f;
            break;
        }
        case FilterType::HighCut: // low pass
        {
            const double k = 1.0 / q;
            c.g = (float) g0; c.k = (float) k;
            c.m0 = 0.0f; c.m1 = 0.0f; c.m2 = 1.0f;
            break;
        }
        case FilterType::Notch:
        {
            const double k = 1.0 / q;
            c.g = (float) g0; c.k = (float) k;
            c.m0 = 1.0f; c.m1 = (float) -k; c.m2 = 0.0f;
            break;
        }
        case FilterType::BandPass:
        {
            const double k = 1.0 / q;
            c.g = (float) g0; c.k = (float) k;
            c.m0 = 0.0f; c.m1 = (float) k; c.m2 = 0.0f;
            break;
        }
    }

    c.finish();
    return c;
}

/** Complex response of an SVF section at angular frequency w (radians/sample). */
inline std::complex<double> svfResponse (const SVFCoeffs& c, double w) noexcept
{
    if (c.g <= 0.0f)
        return { (double) c.m0, 0.0 };

    const std::complex<double> s (0.0, std::tan (std::min (w, kPi * 0.9999) * 0.5) / (double) c.g);
    const std::complex<double> den = s * s + (double) c.k * s + 1.0;
    return (double) c.m0 + ((double) c.m1 * s + (double) c.m2) / den;
}

//==============================================================================
/** Per-channel state of one SVF section. */
struct SVFState
{
    float ic1 = 0.0f, ic2 = 0.0f;

    void reset() noexcept { ic1 = ic2 = 0.0f; }

    inline float process (const SVFCoeffs& c, float v0) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = c.a1 * ic1 + c.a2 * v3;
        const float v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
    }

    void snapToZero() noexcept
    {
        if (std::abs (ic1) < 1.0e-20f) ic1 = 0.0f;
        if (std::abs (ic2) < 1.0e-20f) ic2 = 0.0f;
    }
};

//==============================================================================
/** First-order TPT section (used for odd-order cut slopes). */
struct OnePoleCoeffs
{
    float G = 0.0f;  // g / (1 + g)
    float g = 0.0f;
    bool highPass = true;

    static OnePoleCoeffs design (double fc, double fs, bool hp) noexcept
    {
        OnePoleCoeffs c;
        c.g = (float) std::tan (kPi * clampFreq (fc, fs) / fs);
        c.G = c.g / (1.0f + c.g);
        c.highPass = hp;
        return c;
    }

    static OnePoleCoeffs lerp (const OnePoleCoeffs& a, const OnePoleCoeffs& b, float t) noexcept
    {
        OnePoleCoeffs c = b;
        c.g = a.g + (b.g - a.g) * t;
        c.G = a.G + (b.G - a.G) * t;
        return c;
    }
};

inline std::complex<double> onePoleResponse (const OnePoleCoeffs& c, double w) noexcept
{
    if (c.g <= 0.0f)
        return { 1.0, 0.0 };
    const std::complex<double> s (0.0, std::tan (std::min (w, kPi * 0.9999) * 0.5) / (double) c.g);
    return c.highPass ? s / (s + 1.0) : 1.0 / (s + 1.0);
}

struct OnePoleState
{
    float s = 0.0f;
    void reset() noexcept { s = 0.0f; }

    inline float process (const OnePoleCoeffs& c, float x) noexcept
    {
        const float v = (x - s) * c.G;
        const float lp = v + s;
        s = lp + v;
        return c.highPass ? x - lp : lp;
    }
};

//==============================================================================
/** A complete EQ band filter: up to one first-order and four second-order sections. */
struct BandFilterDesign
{
    static constexpr int maxSections = 4;
    std::array<SVFCoeffs, maxSections> sec {};
    int numSections = 0;
    bool hasOnePole = false;
    OnePoleCoeffs onePole {};

    std::complex<double> response (double w) const noexcept
    {
        std::complex<double> h (1.0, 0.0);
        if (hasOnePole)
            h *= onePoleResponse (onePole, w);
        for (int i = 0; i < numSections; ++i)
            h *= svfResponse (sec[(size_t) i], w);
        return h;
    }

    double magnitudeDb (double freq, double fs) const noexcept
    {
        const double w = 2.0 * kPi * freq / fs;
        return 20.0 * std::log10 (std::max (1.0e-12, std::abs (response (w))));
    }

    static BandFilterDesign lerp (const BandFilterDesign& a, const BandFilterDesign& b, float t) noexcept
    {
        BandFilterDesign r = b;
        if (a.numSections == b.numSections && a.hasOnePole == b.hasOnePole)
        {
            for (int i = 0; i < b.numSections; ++i)
                r.sec[(size_t) i] = SVFCoeffs::lerp (a.sec[(size_t) i], b.sec[(size_t) i], t);
            if (b.hasOnePole)
                r.onePole = OnePoleCoeffs::lerp (a.onePole, b.onePole, t);
        }
        return r;
    }
};

/** Slope choices for cut filters (dB/oct). */
constexpr std::array<int, 6> kCutSlopes { 6, 12, 18, 24, 36, 48 };

/** Designs the full band filter.  slopeIndex is used only for cut types. */
inline BandFilterDesign designBand (FilterType type, double fc, double q, double gainDb,
                                    int slopeIndex, double fs) noexcept
{
    BandFilterDesign d;

    if (! typeIsCut (type))
    {
        d.numSections = 1;
        d.sec[0] = designSVF (type, fc, q, gainDb, fs);
        return d;
    }

    const int slope = kCutSlopes[(size_t) std::clamp (slopeIndex, 0, (int) kCutSlopes.size() - 1)];
    const int order = slope / 6;
    const bool hp = (type == FilterType::LowCut);
    const double resonanceScale = std::max (0.05, q) / 0.70710678118654752;

    if (order % 2 == 1)
    {
        d.hasOnePole = true;
        d.onePole = OnePoleCoeffs::design (fc, fs, hp);
    }

    const int numBiquads = order / 2;
    d.numSections = numBiquads;

    // Butterworth section Qs
    double maxQ = 0.0;
    int maxIdx = 0;
    std::array<double, BandFilterDesign::maxSections> qs {};
    for (int i = 0; i < numBiquads; ++i)
    {
        double qq;
        if (order % 2 == 0)
            qq = 1.0 / (2.0 * std::cos ((2.0 * (i + 1) - 1.0) * kPi / (2.0 * order)));
        else
            qq = 1.0 / (2.0 * std::cos ((i + 1) * kPi / order));
        qs[(size_t) i] = qq;
        if (qq > maxQ) { maxQ = qq; maxIdx = i; }
    }

    for (int i = 0; i < numBiquads; ++i)
    {
        double qq = qs[(size_t) i];
        if (i == maxIdx)
            qq *= resonanceScale;
        d.sec[(size_t) i] = designSVF (type, fc, qq, 0.0, fs);
    }

    return d;
}

/** Per-channel runtime state for a BandFilterDesign. */
struct BandFilterState
{
    std::array<SVFState, BandFilterDesign::maxSections> sec {};
    OnePoleState onePole {};

    void reset() noexcept
    {
        for (auto& s : sec) s.reset();
        onePole.reset();
    }

    inline float process (const BandFilterDesign& d, float x) noexcept
    {
        if (d.hasOnePole)
            x = onePole.process (d.onePole, x);
        for (int i = 0; i < d.numSections; ++i)
            x = sec[(size_t) i].process (d.sec[(size_t) i], x);
        return x;
    }

    void snapToZero() noexcept
    {
        for (auto& s : sec) s.snapToZero();
        if (std::abs (onePole.s) < 1.0e-20f) onePole.s = 0.0f;
    }
};

} // namespace ns
