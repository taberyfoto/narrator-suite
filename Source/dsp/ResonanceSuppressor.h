// Narrator Suite - dynamic resonance suppressor (spectral, STFT based)
//
// Every frame the (channel-linked) spectrum is lightly smoothed (wide enough to average
// out individual voice harmonics) and compared with a broad spectral envelope.  Regions
// that stick out above the envelope are attenuated by a per-bin gain that follows them
// with attack / release.  Analysis and synthesis use Hann windows with 75 % overlap, so
// with no reduction the output is an exact, delayed copy of the input.
#pragma once

#include "FFT.h"
#include "SVF.h"
#include <vector>
#include <atomic>
#include <array>
#include <algorithm>

namespace ns
{
struct ResonanceSettings
{
    float depthDb = 6.0f;       // maximum reduction
    float sensitivity = 5.0f;   // 0..10, higher = reacts to smaller peaks
    float sharpness = 5.0f;     // 0..10, higher = narrower detection and reduction
    float attackMs = 5.0f;
    float releaseMs = 60.0f;
    float lowHz = 400.0f;
    float highHz = 12000.0f;
    float mix = 1.0f;           // 0..1
    bool delta = false;         // listen to what is being removed
};

class ResonanceSuppressor
{
public:
    static constexpr int maxChannels = 2;
    static constexpr int overlap = 4;
    static constexpr int displayPoints = 256;
    static constexpr int minOrder = 8, maxOrder = 13;

    /** quality: 0 = low latency, 1 = standard, 2 = high resolution */
    static int fftOrderFor (int quality, double sampleRate) noexcept
    {
        int order = 9 + std::clamp (quality, 0, 2);          // 512 / 1024 / 2048 at 44.1 / 48 kHz
        if (sampleRate > 60000.0)  ++order;                 // 88.2 / 96 kHz
        if (sampleRate > 120000.0) ++order;                 // 176.4 / 192 kHz
        return std::clamp (order, minOrder, maxOrder);
    }

    void prepare (double sampleRate, int quality)
    {
        fs = sampleRate;
        const int maxN = 1 << maxOrder;
        for (int o = minOrder; o <= maxOrder; ++o)
            ffts[(size_t) (o - minOrder)].prepare (o);
        for (auto& c : chans)
        {
            c.in.assign ((size_t) maxN, 0.0f);
            c.accum.assign ((size_t) maxN, 0.0f);
            c.ready.assign ((size_t) maxN, 0.0f);
            c.dry.assign ((size_t) maxN, 0.0f);
            c.spec.assign ((size_t) maxN, {});
        }
        power.assign ((size_t) maxN, 0.0f);
        powerSm.assign ((size_t) maxN, 0.0f);
        levelDb.assign ((size_t) maxN, 0.0f);
        detail.assign ((size_t) maxN, 0.0f);
        envelope.assign ((size_t) maxN, 0.0f);
        prefix.assign ((size_t) maxN + 1, 0.0);
        dq.assign ((size_t) maxN + 1, 0);
        tilt.assign ((size_t) maxN, 0.0f);
        resid.assign ((size_t) maxN, 0.0f);
        tiltSlope.assign ((size_t) maxN, 0.0f);
        nearLevel.assign ((size_t) maxN, 0.0f);
        for (auto* v : { &pX, &pY, &pXX, &pXY }) v->assign ((size_t) maxN + 1, 0.0);
        target.assign ((size_t) maxN, 0.0f);
        spread.assign ((size_t) maxN, 0.0f);
        reduction.assign ((size_t) maxN, 0.0f);
        weight.assign ((size_t) maxN, 0.0f);
        window.assign ((size_t) maxN, 0.0f);
        setQuality (quality);
    }

    /** Must not be called concurrently with process(). Does not allocate. */
    void setQuality (int quality) noexcept
    {
        currentQuality = quality;
        order = fftOrderFor (quality, fs);
        N = 1 << order;
        hop = N / overlap;
        fft = &ffts[(size_t) (order - minOrder)];
        for (int i = 0; i < N; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * (float) kPi * (float) i / (float) N);
        // analysis * synthesis Hann windows at 75 % overlap sum to 1.5; IFFT is unscaled
        norm = 1.0f / (1.5f * (float) N);
        lastLow = lastHigh = -1.0f;
        reset();
    }

    int getQuality() const noexcept { return currentQuality; }
    int getLatencySamples() const noexcept { return N; }
    int getFFTSize() const noexcept { return N; }

    void reset() noexcept
    {
        for (auto& c : chans)
        {
            std::fill (c.in.begin(), c.in.end(), 0.0f);
            std::fill (c.accum.begin(), c.accum.end(), 0.0f);
            std::fill (c.ready.begin(), c.ready.end(), 0.0f);
            std::fill (c.dry.begin(), c.dry.end(), 0.0f);
            c.dryPos = 0;
        }
        std::fill (reduction.begin(), reduction.end(), 0.0f);
        std::fill (powerSm.begin(), powerSm.end(), 0.0f);
        count = 0;
        for (auto& d : displayA) d.store (0.0f);
        maxReductionDisplay.store (0.0f);
    }

    void setSettings (const ResonanceSettings& s) noexcept { settings = s; }

    /** Reduction in dB (positive numbers) at displayPoints log-spaced frequencies 20 Hz..20 kHz. */
    float getDisplayReduction (int i) const noexcept { return displayA[(size_t) i].load (std::memory_order_relaxed); }
    static double displayFrequency (int i) noexcept
    {
        return 20.0 * std::pow (1000.0, (double) i / (double) (displayPoints - 1));
    }

    float getMaxReductionDb() const noexcept { return maxReductionDisplay.load (std::memory_order_relaxed); }

    void process (float* const* channels, int numChannels, int numSamples) noexcept
    {
        numChannels = std::min (numChannels, maxChannels);
        const float mix = std::clamp (settings.mix, 0.0f, 1.0f);
        const bool delta = settings.delta;

        for (int i = 0; i < numSamples; ++i)
        {
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto& c = chans[(size_t) ch];
                const float x = channels[ch][i];

                const float dryDelayed = c.dry[(size_t) c.dryPos];
                c.dry[(size_t) c.dryPos] = x;
                if (++c.dryPos >= N) c.dryPos = 0;

                c.in[(size_t) (N - hop + count)] = x;
                const float wet = c.ready[(size_t) count];

                channels[ch][i] = delta ? (dryDelayed - wet)
                                        : (dryDelayed + mix * (wet - dryDelayed));
            }

            if (++count >= hop)
            {
                count = 0;
                processFrame (numChannels);
            }
        }
    }

#ifdef NS_DEBUG_RES
public:
#else
private:
#endif
    struct Channel
    {
        std::vector<float> in, accum, ready, dry;
        std::vector<FFT::cpx> spec;
        int dryPos = 0;
    };

    void updateWeights() noexcept
    {
        if (settings.lowHz == lastLow && settings.highHz == lastHigh)
            return;
        lastLow = settings.lowHz;
        lastHigh = settings.highHz;
        const int bins = N / 2 + 1;
        const double lo = std::min (settings.lowHz, settings.highHz);
        const double hi = std::max (settings.lowHz, settings.highHz);
        for (int k = 0; k < bins; ++k)
        {
            const double f = (double) k * fs / (double) N;
            double w = 1.0;
            if (f <= 0.0)
                w = 0.0;
            else if (f < lo)
            {
                const double oct = std::log2 (lo / f);
                w = oct >= 0.5 ? 0.0 : 0.5 + 0.5 * std::cos (kPi * oct / 0.5);
            }
            else if (f > hi)
            {
                const double oct = std::log2 (f / hi);
                w = oct >= 0.5 ? 0.0 : 0.5 + 0.5 * std::cos (kPi * oct / 0.5);
            }
            if (f > fs * 0.475)
                w = 0.0;
            weight[(size_t) k] = (float) w;
        }
    }

    void neighbourhood (int k, double halfOct, double minHalfHz, int bins, int& lo, int& hi) const noexcept
    {
        const double ratio = std::pow (2.0, halfOct);
        const double minBins = minHalfHz * (double) N / fs;
        const double kd = (double) k;
        lo = (int) std::floor (std::min (kd / ratio, kd - minBins) + 0.5);
        hi = (int) std::floor (std::max (kd * ratio, kd + minBins) + 0.5);
        lo = std::clamp (lo, 0, bins - 1);
        hi = std::clamp (hi, lo, bins - 1);
    }

    /** Box mean of src over +-halfOct octaves (at least +-minHalfHz) around each bin. */
    void smooth (const std::vector<float>& src, std::vector<float>& dst, double halfOct,
                 double minHalfHz, int bins) noexcept
    {
        prefix[0] = 0.0;
        for (int k = 0; k < bins; ++k)
            prefix[(size_t) k + 1] = prefix[(size_t) k] + (double) src[(size_t) k];

        for (int k = 0; k < bins; ++k)
        {
            int lo, hi;
            neighbourhood (k, halfOct, minHalfHz, bins, lo, hi);
            dst[(size_t) k] = (float) ((prefix[(size_t) hi + 1] - prefix[(size_t) lo]) / (double) (hi - lo + 1));
        }
    }

    /** Sliding maximum of src over +-halfOct (at least +-minHalfHz).  Window edges only move
        forward with k, so a monotonic deque gives O(bins). */
    void maxFilter (const std::vector<float>& src, std::vector<float>& dst, double halfOct,
                    double minHalfHz, int bins) noexcept
    {
        int head = 0, tail = 0, nextIn = 0;
        for (int k = 0; k < bins; ++k)
        {
            int lo, hi;
            neighbourhood (k, halfOct, minHalfHz, bins, lo, hi);
            while (nextIn <= hi)
            {
                while (tail > head && src[(size_t) dq[(size_t) tail - 1]] <= src[(size_t) nextIn]) --tail;
                dq[(size_t) tail++] = nextIn++;
            }
            while (dq[(size_t) head] < lo) ++head;
            dst[(size_t) k] = src[(size_t) dq[(size_t) head]];
        }
    }

    /** Spectral "surroundings" of each bin.  A broad straight-line tilt (over log frequency)
        is removed first; then the mean of what remains is taken separately below and above
        the bin (excluding the bin's own neighbourhood) and the higher side is used.  Natural
        tilt, spectral edges (e.g. after a steep low pass) and the voice's own shape are thereby
        not mistaken for resonances, while a bump that sticks out on both sides is. */
    void localTrend (const std::vector<float>& src, std::vector<float>& dst, std::vector<float>& nearDst,
                     double halfOct, double minHalfHz, int bins) noexcept
    {
        pX[0] = pY[0] = pXX[0] = pXY[0] = 0.0;
        for (int k = 0; k < bins; ++k)
        {
            const double x = std::log2 (std::max (0.5, (double) k));
            const double y = (double) src[(size_t) k];
            pX[(size_t) k + 1]  = pX[(size_t) k]  + x;
            pY[(size_t) k + 1]  = pY[(size_t) k]  + y;
            pXX[(size_t) k + 1] = pXX[(size_t) k] + x * x;
            pXY[(size_t) k + 1] = pXY[(size_t) k] + x * y;
        }

        auto fit = [this] (int lo, int hi, double xk, double& out, double* slopeOut = nullptr) -> bool
        {
            if (hi - lo + 1 < 3) return false;
            const double n = (double) (hi - lo + 1);
            const double sx = pX[(size_t) hi + 1] - pX[(size_t) lo];
            const double sy = pY[(size_t) hi + 1] - pY[(size_t) lo];
            const double sxx = pXX[(size_t) hi + 1] - pXX[(size_t) lo];
            const double sxy = pXY[(size_t) hi + 1] - pXY[(size_t) lo];
            const double den = n * sxx - sx * sx;
            if (std::abs (den) < 1.0e-12) { out = sy / n; if (slopeOut) *slopeOut = 0.0; return true; }
            const double b = (n * sxy - sx * sy) / den;
            const double a = (sy - b * sx) / n;
            out = a + b * xk;
            if (slopeOut) *slopeOut = b;
            return true;
        };

        // 1) broad tilt: straight line over +-1.5 octaves (at least +-900 Hz)
        for (int k = 0; k < bins; ++k)
        {
            int lo, hi;
            neighbourhood (k, 1.5, 900.0, bins, lo, hi);
            double v, b = 0.0;
            tilt[(size_t) k] = fit (lo, hi, std::log2 (std::max (0.5, (double) k)), v, &b) ? (float) v : src[(size_t) k];
            // natural voice tilt only; steeper slopes (filter edges) are not compensated
            tiltSlope[(size_t) k] = (float) std::clamp (b, -6.0, 3.0);
            resid[(size_t) k] = src[(size_t) k] - tilt[(size_t) k];
        }

        // 2) mean residual on each side (bin's own neighbourhood excluded); the higher side wins
        prefix[0] = 0.0;
        for (int k = 0; k < bins; ++k)
            prefix[(size_t) k + 1] = prefix[(size_t) k] + (double) resid[(size_t) k];
        auto mean = [this] (int lo, int hi, double& out) -> bool
        {
            if (hi - lo + 1 < 2) return false;
            out = (prefix[(size_t) hi + 1] - prefix[(size_t) lo]) / (double) (hi - lo + 1);
            return true;
        };

        for (int k = 0; k < bins; ++k)
        {
            int lo, hi, ilo, ihi;
            neighbourhood (k, halfOct, minHalfHz, bins, lo, hi);
            neighbourhood (k, halfOct * 0.33, minHalfHz * 0.35, bins, ilo, ihi);
            double left = -1.0e9, right = -1.0e9, v;
            bool any = false;
            if (mean (lo, ilo - 1, v))  { left = v;  any = true; }
            if (mean (ihi + 1, hi, v))  { right = v; any = true; }
            dst[(size_t) k] = tilt[(size_t) k] + (any ? (float) std::max (left, right) : 0.0f);
        }

        // 3) level just beside the bin, corrected only for a natural voice tilt.  A resonance
        //    must be higher than both of its close neighbours - this rejects the top of a
        //    spectral edge (e.g. after a steep low pass).
        prefix[0] = 0.0;
        for (int k = 0; k < bins; ++k)
            prefix[(size_t) k + 1] = prefix[(size_t) k] + (double) src[(size_t) k];
        for (int k = 0; k < bins; ++k)
        {
            int ilo, ihi, olo, ohi;
            neighbourhood (k, halfOct * 0.33, minHalfHz * 0.35, bins, ilo, ihi);
            neighbourhood (k, halfOct * 0.66, minHalfHz * 0.7, bins, olo, ohi);
            const double xk = std::log2 (std::max (0.5, (double) k));
            const double sl = (double) tiltSlope[(size_t) k];
            double left = -1.0e9, right = -1.0e9, v;
            if (mean (olo, ilo - 1, v))
                left = v - sl * (std::log2 (std::max (0.5, 0.5 * (olo + ilo - 1))) - xk);
            if (mean (ihi + 1, ohi, v))
                right = v - sl * (std::log2 (std::max (0.5, 0.5 * (ihi + 1 + ohi))) - xk);
            nearDst[(size_t) k] = (float) std::max (left, right);
        }
    }

    void processFrame (int numChannels) noexcept
    {
        const int bins = N / 2 + 1;
        updateWeights();

        // ---- analysis
        std::fill (power.begin(), power.begin() + bins, 0.0f);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& c = chans[(size_t) ch];
            for (int n = 0; n < N; ++n)
                c.spec[(size_t) n] = FFT::cpx (c.in[(size_t) n] * window[(size_t) n], 0.0f);
            fft->perform (c.spec.data(), false);
            for (int k = 0; k < bins; ++k)
                power[(size_t) k] += std::norm (c.spec[(size_t) k]);
        }

        // short temporal averaging of the power spectrum (reduces random noise peaks),
        // power relative to a full-scale sine (Hann coherent gain = 0.5)
        const float scale = 16.0f / ((float) N * (float) N * (float) std::max (1, numChannels));
        for (int k = 0; k < bins; ++k)
        {
            float& p = powerSm[(size_t) k];
            p += 0.5f * (power[(size_t) k] * scale - p);
        }

        const float sharp = std::clamp (settings.sharpness, 0.0f, 10.0f);
        const float sharpN = sharp / 10.0f;

        // ---- detail spectrum: upper envelope across the voice harmonics (sliding maximum
        //      wider than the harmonic spacing), then lightly smoothed.  Harmonics are thereby
        //      connected into one curve and are never seen as resonances themselves.
        const double detailHalfOct = 0.012 + 0.035 * (1.0 - sharpN);
        maxFilter (powerSm, levelDb, detailHalfOct, 135.0, bins);
        smooth (levelDb, detail, detailHalfOct * 0.6, 70.0, bins);
        float frameMax = -200.0f;
        for (int k = 0; k < bins; ++k)
        {
            const float l = 10.0f * std::log10 (detail[(size_t) k] + 1.0e-20f);
            detail[(size_t) k] = l;
            frameMax = std::max (frameMax, l);
        }

        // ---- local spectral trend (+-0.75 octave, at least +-400 Hz)
        localTrend (detail, envelope, nearLevel, 0.75, 400.0, bins);

        const float depth = std::clamp (settings.depthDb, 0.0f, 30.0f);
        const float sens = std::clamp (settings.sensitivity, 0.0f, 10.0f);
        const float threshold = 0.45f * (10.0f - sens);      // dB above the surroundings
        const float floorDb = std::max (-90.0f, frameMax - 50.0f);

        for (int k = 0; k < bins; ++k)
        {
            float t = 0.0f;
            const float l = detail[(size_t) k];
            if (l > floorDb)
            {
                const float excess = std::min (l - envelope[(size_t) k], l - nearLevel[(size_t) k]) - threshold;
                if (excess > 0.0f)
                    t = std::min (depth, excess * 1.1f);
                t *= std::clamp ((l - floorDb) / 10.0f, 0.0f, 1.0f);
            }
            target[(size_t) k] = t * weight[(size_t) k];
        }

        // ---- sharpness: spread of the reduction across frequency
        const double spreadHalfOct = 0.01 + 0.16 * (1.0 - sharpN);
        smooth (target, spread, spreadHalfOct, 20.0, bins);
        for (int k = 0; k < bins; ++k)
            spread[(size_t) k] = std::max (spread[(size_t) k], target[(size_t) k] * (0.5f + 0.4f * sharpN));

        // ---- temporal smoothing per bin
        const float hopSec = (float) hop / (float) fs;
        const float aA = 1.0f - std::exp (-hopSec / (std::max (0.5f, settings.attackMs) * 0.001f));
        const float aR = 1.0f - std::exp (-hopSec / (std::max (1.0f, settings.releaseMs) * 0.001f));
        float maxRed = 0.0f;
        for (int k = 0; k < bins; ++k)
        {
            float& r = reduction[(size_t) k];
            const float t = spread[(size_t) k];
            r += (t > r ? aA : aR) * (t - r);
            if (r < 1.0e-4f) r = 0.0f;
            maxRed = std::max (maxRed, r);
        }
        maxReductionDisplay.store (maxRed, std::memory_order_relaxed);

        // ---- apply + synthesis
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& c = chans[(size_t) ch];
            for (int k = 0; k < bins; ++k)
            {
                const float r = reduction[(size_t) k];
                if (r > 0.0f)
                    c.spec[(size_t) k] *= dbToGain (-r);
                if (k > 0 && k < N / 2)
                    c.spec[(size_t) (N - k)] = std::conj (c.spec[(size_t) k]);
            }
            fft->perform (c.spec.data(), true);

            for (int n = 0; n < N; ++n)
                c.accum[(size_t) n] += c.spec[(size_t) n].real() * window[(size_t) n] * norm;

            // the first hop samples are now complete
            std::copy (c.accum.begin(), c.accum.begin() + hop, c.ready.begin());
            std::move (c.accum.begin() + hop, c.accum.begin() + N, c.accum.begin());
            std::fill (c.accum.begin() + (N - hop), c.accum.begin() + N, 0.0f);

            std::move (c.in.begin() + hop, c.in.begin() + N, c.in.begin());
        }

        // ---- display (log spaced)
        for (int i = 0; i < displayPoints; ++i)
        {
            const double f = displayFrequency (i);
            const double binF = f * (double) N / fs;
            const int k0 = std::clamp ((int) binF, 0, bins - 1);
            const int k1 = std::min (k0 + 1, bins - 1);
            const float frac = (float) (binF - (double) k0);
            const float v = reduction[(size_t) k0] + frac * (reduction[(size_t) k1] - reduction[(size_t) k0]);
            displayA[(size_t) i].store (f < fs * 0.5 ? v : 0.0f, std::memory_order_relaxed);
        }
    }

    double fs = 48000.0;
    int order = 10, N = 1024, hop = 256, count = 0, currentQuality = 1;
    float norm = 1.0f;
    float lastLow = -1.0f, lastHigh = -1.0f;
    std::array<FFT, (size_t) (maxOrder - minOrder + 1)> ffts;
    FFT* fft = nullptr;
    ResonanceSettings settings;
    std::array<Channel, maxChannels> chans;
    std::vector<float> power, powerSm, levelDb, detail, envelope, target, spread, reduction, weight, window;
    std::vector<double> prefix, pX, pY, pXX, pXY;
    std::vector<int> dq;
    std::vector<float> tilt, tiltSlope, resid, nearLevel;
    std::array<std::atomic<float>, displayPoints> displayA {};
    std::atomic<float> maxReductionDisplay { 0.0f };
};
} // namespace ns
