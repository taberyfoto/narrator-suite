// Narrator Suite - metering: ITU-R BS.1770-4 / EBU R128 loudness, RMS, peak, noise floor
#pragma once

#include <atomic>
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>

namespace ns
{
/** Simple peak + RMS meter for the level bars.  Peak is held until read by the GUI. */
class LevelMeter
{
public:
    void prepare (double fs) { rmsCoef = 1.0 - std::exp (-1.0 / (0.3 * fs)); reset(); }
    void reset() noexcept { for (auto& m : ms) m = 0.0; for (auto& p : peak) p.store (0.0f); }

    void process (const float* const* ch, int numCh, int n) noexcept
    {
        numCh = std::min (numCh, 2);
        for (int c = 0; c < numCh; ++c)
        {
            float pk = 0.0f;
            double m = ms[(size_t) c];
            for (int i = 0; i < n; ++i)
            {
                const float x = ch[c][i];
                pk = std::max (pk, std::abs (x));
                m += rmsCoef * ((double) x * x - m);
            }
            if (m < 1.0e-30) m = 0.0;
            ms[(size_t) c] = m;
            rms[(size_t) c].store ((float) std::sqrt (m), std::memory_order_relaxed);
            float cur = peak[(size_t) c].load (std::memory_order_relaxed);
            while (pk > cur && ! peak[(size_t) c].compare_exchange_weak (cur, pk, std::memory_order_relaxed)) {}
        }
        channels.store (numCh, std::memory_order_relaxed);
    }

    float readPeakAndReset (int c) noexcept { return peak[(size_t) c].exchange (0.0f, std::memory_order_relaxed); }
    float getRms (int c) const noexcept { return rms[(size_t) c].load (std::memory_order_relaxed); }
    int getNumChannels() const noexcept { return channels.load (std::memory_order_relaxed); }

private:
    double rmsCoef = 0.001;
    std::array<double, 2> ms {};
    std::array<std::atomic<float>, 2> peak {}, rms {};
    std::atomic<int> channels { 1 };
};

//==============================================================================
class LoudnessMeter
{
public:
    static constexpr int histBins = 1600;           // -70 .. +10 LUFS, 0.05 LU steps
    static constexpr double histMin = -70.0, histStep = 0.05;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        designKWeighting();
        blockLen = std::max (1, (int) std::round (fs * 0.1));
        reset();
    }

    void requestReset() noexcept { resetRequested.store (true); }

    void setDualMono (bool b) noexcept { dualMono = b; }

    void process (const float* const* ch, int numCh, int n) noexcept
    {
        if (resetRequested.exchange (false))
            reset();

        numCh = std::min (numCh, 2);
        const double chanWeight = (numCh == 1 && dualMono) ? 2.0 : 1.0;

        for (int i = 0; i < n; ++i)
        {
            double kSum = 0.0, rawSq = 0.0;
            for (int c = 0; c < numCh; ++c)
            {
                const double x = (double) ch[c][i];
                const double y = kFilter (c, x);
                kSum += y * y;
                rawSq += x * x;
                truePeakish = std::max (truePeakish, std::abs (x));
            }
            blockK += kSum * chanWeight;
            blockRaw += rawSq / (double) numCh;

            if (++blockPos >= blockLen)
                finishBlock();
        }
    }

    // ---- results (read by GUI)
    float getMomentary() const noexcept  { return momentary.load (std::memory_order_relaxed); }
    float getShortTerm() const noexcept  { return shortTerm.load (std::memory_order_relaxed); }
    float getIntegrated() const noexcept { return integrated.load (std::memory_order_relaxed); }
    float getTotalRmsDb() const noexcept { return totalRms.load (std::memory_order_relaxed); }
    float getMaxPeakDb() const noexcept  { return maxPeak.load (std::memory_order_relaxed); }
    float getNoiseFloorDb() const noexcept { return noiseFloor.load (std::memory_order_relaxed); }
    double getMeasuredSeconds() const noexcept { return measuredSeconds.load (std::memory_order_relaxed); }

private:
    struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

    void designKWeighting()
    {
        // pre-filter (high shelf) - same derivation as libebur128, valid for any sample rate
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (3.14159265358979323846 * f0 / fs);
            const double Vh = std::pow (10.0, G / 20.0);
            const double Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
            shelf.b1 = 2.0 * (K * K - Vh) / a0;
            shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
            shelf.a1 = 2.0 * (K * K - 1.0) / a0;
            shelf.a2 = (1.0 - K / Q + K * K) / a0;
        }
        // RLB high pass
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (3.14159265358979323846 * f0 / fs);
            const double a0 = 1.0 + K / Q + K * K;
            hp.b0 = 1.0; hp.b1 = -2.0; hp.b2 = 1.0;
            hp.a1 = 2.0 * (K * K - 1.0) / a0;
            hp.a2 = (1.0 - K / Q + K * K) / a0;
        }
    }

    double kFilter (int c, double x) noexcept
    {
        auto& s = state[(size_t) c];
        // DF2T
        double y = shelf.b0 * x + s[0];
        s[0] = shelf.b1 * x - shelf.a1 * y + s[1];
        s[1] = shelf.b2 * x - shelf.a2 * y;
        const double z = hp.b0 * y + s[2];
        s[2] = hp.b1 * y - hp.a1 * z + s[3];
        s[3] = hp.b2 * y - hp.a2 * z;
        return z;
    }

    static double energyToLufs (double e) noexcept
    {
        return e > 0.0 ? -0.691 + 10.0 * std::log10 (e) : -200.0;
    }

    void finishBlock() noexcept
    {
        const double eK = blockK / (double) blockLen;
        const double eRaw = blockRaw / (double) blockLen;
        blockK = blockRaw = 0.0;
        blockPos = 0;

        subK[(size_t) subIndex] = eK;
        subRaw[(size_t) subIndex] = eRaw;
        subIndex = (subIndex + 1) % (int) subK.size();
        if (subCount < (int) subK.size()) ++subCount;

        // momentary (400 ms) and short term (3 s)
        auto meanOfLast = [this] (const std::array<double, 30>& arr, int num)
        {
            double s = 0.0;
            const int cnt = std::min (num, subCount);
            for (int j = 1; j <= cnt; ++j)
                s += arr[(size_t) ((subIndex - j + 30) % 30)];
            return cnt > 0 ? s / (double) num : 0.0;
        };

        const double eM = meanOfLast (subK, 4);
        momentary.store ((float) energyToLufs (eM), std::memory_order_relaxed);
        shortTerm.store ((float) energyToLufs (meanOfLast (subK, 30)), std::memory_order_relaxed);

        // gating block (400 ms, 75 % overlap -> one every 100 ms)
        if (subCount >= 4)
        {
            const double l = energyToLufs (eM);
            if (l > histMin)
            {
                const int bin = std::clamp ((int) ((l - histMin) / histStep), 0, histBins - 1);
                histCount[(size_t) bin] += 1;
                histEnergy[(size_t) bin] += eM;
                updateIntegrated();
            }
        }

        // ACX style RMS (ignores digital silence, e.g. stopped transport)
        const double rawDb = eRaw > 0.0 ? 10.0 * std::log10 (eRaw) : -200.0;
        if (rawDb > -90.0)
        {
            rmsSum += eRaw;
            rmsBlocks += 1;
            totalRms.store ((float) (10.0 * std::log10 (rmsSum / (double) rmsBlocks)), std::memory_order_relaxed);
            measuredSeconds.store (rmsBlocks * 0.1, std::memory_order_relaxed);
        }

        // noise floor: quietest 500 ms window, digital silence excluded
        {
            const double e5 = meanOfLast (subRaw, 5);
            const double db5 = e5 > 0.0 ? 10.0 * std::log10 (e5) : -200.0;
            bool allLive = subCount >= 5;
            for (int j = 1; j <= 5 && allLive; ++j)
                if (subRaw[(size_t) ((subIndex - j + 30) % 30)] < 1.0e-10) allLive = false; // < -100 dBFS
            if (allLive && db5 < noiseFloorDb)
            {
                noiseFloorDb = db5;
                noiseFloor.store ((float) db5, std::memory_order_relaxed);
            }
        }

        const float pk = truePeakish > 0.0 ? (float) (20.0 * std::log10 (truePeakish)) : -200.0f;
        maxPeak.store (pk, std::memory_order_relaxed);
    }

    void updateIntegrated() noexcept
    {
        double eSum = 0.0, cnt = 0.0;
        for (int b = 0; b < histBins; ++b)
        {
            eSum += histEnergy[(size_t) b];
            cnt += histCount[(size_t) b];
        }
        if (cnt <= 0.0) return;
        const double relGate = energyToLufs (eSum / cnt) - 10.0;
        const int startBin = std::clamp ((int) std::ceil ((relGate - histMin) / histStep), 0, histBins);
        double e2 = 0.0, c2 = 0.0;
        for (int b = startBin; b < histBins; ++b)
        {
            e2 += histEnergy[(size_t) b];
            c2 += histCount[(size_t) b];
        }
        if (c2 > 0.0)
            integrated.store ((float) energyToLufs (e2 / c2), std::memory_order_relaxed);
    }

    void reset() noexcept
    {
        for (auto& s : state) s.fill (0.0);
        blockK = blockRaw = 0.0; blockPos = 0;
        subK.fill (0.0); subRaw.fill (0.0); subIndex = 0; subCount = 0;
        histCount.fill (0.0); histEnergy.fill (0.0);
        rmsSum = 0.0; rmsBlocks = 0;
        noiseFloorDb = 0.0;
        truePeakish = 0.0;
        momentary.store (-200.0f); shortTerm.store (-200.0f); integrated.store (-200.0f);
        totalRms.store (-200.0f); maxPeak.store (-200.0f); noiseFloor.store (-200.0f);
        measuredSeconds.store (0.0);
    }

    double fs = 48000.0;
    bool dualMono = false;
    Biquad shelf, hp;
    std::array<std::array<double, 4>, 2> state {};
    int blockLen = 4800, blockPos = 0;
    double blockK = 0.0, blockRaw = 0.0;
    std::array<double, 30> subK {}, subRaw {};
    int subIndex = 0, subCount = 0;
    std::array<double, histBins> histCount {}, histEnergy {};
    double rmsSum = 0.0; long long rmsBlocks = 0;
    double noiseFloorDb = 0.0;
    double truePeakish = 0.0;
    std::atomic<bool> resetRequested { false };
    std::atomic<float> momentary { -200.0f }, shortTerm { -200.0f }, integrated { -200.0f },
                       totalRms { -200.0f }, maxPeak { -200.0f }, noiseFloor { -200.0f };
    std::atomic<double> measuredSeconds { 0.0 };
};
} // namespace ns
