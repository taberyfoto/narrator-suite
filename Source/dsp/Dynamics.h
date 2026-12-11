// Narrator Suite - expander/gate, compressor, de-esser and lookahead limiter
#pragma once

#include "SVF.h"
#include "DynamicEQ.h"   // softKneeOver
#include <atomic>
#include <vector>
#include <deque>

namespace ns
{
inline float msToCoef (float ms, double fs) noexcept
{
    return 1.0f - std::exp (-1.0f / (std::max (0.01f, ms) * 0.001f * (float) fs));
}

/** Tracks the minimum gain (in dB) over a display period, read and reset by the GUI. */
struct GainReductionMeter
{
    std::atomic<float> minDb { 0.0f };
    void push (float db) noexcept
    {
        float cur = minDb.load (std::memory_order_relaxed);
        while (db < cur && ! minDb.compare_exchange_weak (cur, db, std::memory_order_relaxed)) {}
    }
    float readAndReset() noexcept { return minDb.exchange (0.0f, std::memory_order_relaxed); }
};

//==============================================================================
struct ExpanderSettings
{
    float thresholdDb = -50.0f;
    float rangeDb = -12.0f;   // maximum attenuation (negative)
    float ratio = 2.0f;
    float attackMs = 2.0f;
    float holdMs = 120.0f;
    float releaseMs = 250.0f;
};

/** Downward expander for the pauses between phrases (with hold and hysteresis). */
class Expander
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        scHP = designSVF (FilterType::LowCut, 120.0, 0.7071, 0.0, fs);
        detAttack = msToCoef (0.5f, fs);
        detRelease = msToCoef (40.0f, fs);
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : scState) s.reset();
        env = 0.0f; gainDb = 0.0f; holdCounter = 0; open = false;
    }

    void setSettings (const ExpanderSettings& s) noexcept { settings = s; }

    void process (float* const* ch, int numCh, int n) noexcept
    {
        numCh = std::min (numCh, 2);
        const float aOpen = msToCoef (settings.attackMs, fs);
        const float aClose = msToCoef (settings.releaseMs, fs);
        const int holdSamples = (int) (settings.holdMs * 0.001f * (float) fs);
        const float range = std::min (0.0f, settings.rangeDb);
        const float thr = settings.thresholdDb;
        const float hyst = 3.0f;
        float minGain = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            float x = 0.0f;
            for (int c = 0; c < numCh; ++c)
                x = std::max (x, std::abs (scState[(size_t) c].process (scHP, ch[c][i])));
            env += (x > env ? detAttack : detRelease) * (x - env);
            const float lvl = gainToDb (env);

            if (lvl >= thr) { open = true; holdCounter = holdSamples; }
            else if (lvl < thr - hyst)
            {
                if (holdCounter > 0) --holdCounter;
                else open = false;
            }
            else if (holdCounter > 0) --holdCounter;

            float targetDb = 0.0f;
            if (! open)
                targetDb = std::max (range, (lvl - thr) * (std::max (1.0f, settings.ratio) - 1.0f));

            gainDb += (targetDb > gainDb ? aOpen : aClose) * (targetDb - gainDb);
            const float g = dbToGain (gainDb);
            for (int c = 0; c < numCh; ++c)
                ch[c][i] *= g;
            minGain = std::min (minGain, gainDb);
        }
        meter.push (minGain);
        for (auto& s : scState) s.snapToZero();
    }

    GainReductionMeter meter;

private:
    double fs = 48000.0;
    ExpanderSettings settings;
    SVFCoeffs scHP;
    std::array<SVFState, 2> scState {};
    float detAttack = 0.1f, detRelease = 0.01f;
    float env = 0.0f, gainDb = 0.0f;
    int holdCounter = 0;
    bool open = false;
};

//==============================================================================
struct CompressorSettings
{
    float thresholdDb = -20.0f;
    float ratio = 3.0f;
    float attackMs = 10.0f;
    float releaseMs = 120.0f;
    float kneeDb = 6.0f;
    float makeupDb = 0.0f;
    float mix = 1.0f;
};

/** Feed-forward compressor with a short RMS detector and log-domain branching smoothing. */
class Compressor
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        scHP = designSVF (FilterType::LowCut, 70.0, 0.7071, 0.0, fs);
        rmsCoef = msToCoef (3.0f, fs);
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : scState) s.reset();
        ms = 0.0f; grDb = 0.0f;
    }

    void setSettings (const CompressorSettings& s) noexcept { settings = s; }

    void process (float* const* ch, int numCh, int n) noexcept
    {
        numCh = std::min (numCh, 2);
        const float aA = msToCoef (settings.attackMs, fs);
        const float aR = msToCoef (settings.releaseMs, fs);
        const float makeup = dbToGain (settings.makeupDb);
        const float mix = std::clamp (settings.mix, 0.0f, 1.0f);
        float minGain = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            float sq = 0.0f;
            for (int c = 0; c < numCh; ++c)
            {
                const float s = scState[(size_t) c].process (scHP, ch[c][i]);
                sq = std::max (sq, s * s);
            }
            ms += rmsCoef * (sq - ms);
            // RMS of a sine is 3 dB below its peak; +3 dB keeps the threshold peak-referenced for sines
            const float lvl = 10.0f * std::log10 (ms * 2.0f + 1.0e-20f);
            const float want = -softKneeOver (lvl, settings.thresholdDb, settings.kneeDb, settings.ratio);
            grDb += (want < grDb ? aA : aR) * (want - grDb);

            const float g = dbToGain (grDb) * makeup;
            for (int c = 0; c < numCh; ++c)
            {
                float& x = ch[c][i];
                x = x * (1.0f - mix) + x * g * mix;
            }
            minGain = std::min (minGain, grDb);
        }
        meter.push (minGain);
        for (auto& s : scState) s.snapToZero();
    }

    GainReductionMeter meter;

private:
    double fs = 48000.0;
    CompressorSettings settings;
    SVFCoeffs scHP;
    std::array<SVFState, 2> scState {};
    float rmsCoef = 0.01f, ms = 0.0f, grDb = 0.0f;
};

//==============================================================================
struct DeEsserSettings
{
    float freq = 6000.0f;
    float thresholdDb = -30.0f;
    float rangeDb = 8.0f;        // maximum reduction (positive)
    bool splitBand = true;       // true: only the highs are reduced, false: whole signal
    bool listen = false;         // hear the detection signal
};

class DeEsser
{
public:
    static constexpr int subBlock = 16;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        aA = msToCoef (0.4f, fs);
        aR = msToCoef (60.0f, fs);
        curShelf = designBand (FilterType::HighShelf, settings.freq, 0.6, 0.0, 1, fs);
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : scState) s.reset();
        for (auto& s : shelfState) s.reset();
        env = 0.0f; grDb = 0.0f;
    }

    void setSettings (const DeEsserSettings& s) noexcept { settings = s; }

    void process (float* const* ch, int numCh, int n) noexcept
    {
        numCh = std::min (numCh, 2);
        const auto scC = designSVF (FilterType::LowCut, settings.freq * 0.8, 0.7071, 0.0, fs);
        const float range = std::max (0.0f, settings.rangeDb);
        float minGain = 0.0f;

        for (int start = 0; start < n; start += subBlock)
        {
            const int len = std::min (subBlock, n - start);
            float scBuf[2][subBlock];

            for (int i = 0; i < len; ++i)
            {
                float x = 0.0f;
                for (int c = 0; c < numCh; ++c)
                {
                    const float s = scState[(size_t) c].process (scC, ch[c][start + i]);
                    scBuf[c][i] = s;
                    x = std::max (x, std::abs (s));
                }
                env += (x > env ? aA : aR) * (x - env);
            }

            const float lvl = gainToDb (env);
            const float want = -std::min (range, softKneeOver (lvl, settings.thresholdDb, 4.0f, 6.0f));
            // gain smoothing at sub-block rate (attack fast, release ~40 ms)
            const float a = want < grDb ? 0.6f : (1.0f - std::exp (-(float) len / (0.04f * (float) fs)));
            const float prevGr = grDb;
            grDb += a * (want - grDb);
            minGain = std::min (minGain, grDb);

            if (settings.listen)
            {
                for (int c = 0; c < numCh; ++c)
                    for (int i = 0; i < len; ++i)
                        ch[c][start + i] = scBuf[c][i];
                continue;
            }

            if (settings.splitBand)
            {
                const auto next = designBand (FilterType::HighShelf, settings.freq, 0.6, grDb, 1, fs);
                for (int i = 0; i < len; ++i)
                {
                    const auto d = BandFilterDesign::lerp (curShelf, next, (float) (i + 1) / (float) len);
                    for (int c = 0; c < numCh; ++c)
                        ch[c][start + i] = shelfState[(size_t) c].process (d, ch[c][start + i]);
                }
                curShelf = next;
            }
            else
            {
                for (int i = 0; i < len; ++i)
                {
                    const float g = dbToGain (prevGr + (grDb - prevGr) * (float) (i + 1) / (float) len);
                    for (int c = 0; c < numCh; ++c)
                        ch[c][start + i] *= g;
                }
            }
        }
        meter.push (minGain);
        for (auto& s : scState) s.snapToZero();
        for (auto& s : shelfState) s.snapToZero();
    }

    GainReductionMeter meter;

private:
    double fs = 48000.0;
    DeEsserSettings settings;
    std::array<SVFState, 2> scState {};
    std::array<BandFilterState, 2> shelfState {};
    BandFilterDesign curShelf;
    float aA = 0.1f, aR = 0.01f, env = 0.0f, grDb = 0.0f;
};

//==============================================================================
struct LimiterSettings
{
    float ceilingDb = -3.0f;
    float releaseMs = 80.0f;
};

/** Lookahead brickwall limiter.  Guarantees |out| <= ceiling (sample peak). */
class Limiter
{
public:
    static constexpr double lookaheadMs = 1.5;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        L = std::max (1, (int) std::round (lookaheadMs * 0.001 * fs));
        const size_t W = (size_t) L + 1;
        for (auto& d : delay) d.assign ((size_t) L, 0.0f);
        gReq.assign (W, 1.0f);
        rBuf.assign (W, 1.0f);
        dequeIdx.assign (W * 2 + 4, 0);
        reset();
    }

    void reset() noexcept
    {
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        std::fill (gReq.begin(), gReq.end(), 1.0f);
        std::fill (rBuf.begin(), rBuf.end(), 1.0f);
        pos = 0; dpos = 0; t = 0;
        dqHead = dqTail = 0;
        rState = 1.0f;
        sum = (double) (L + 1);
        sinceRecalc = 0;
    }

    int getLatencySamples() const noexcept { return L; }
    void setSettings (const LimiterSettings& s) noexcept { settings = s; }

    void process (float* const* ch, int numCh, int n) noexcept
    {
        numCh = std::min (numCh, 2);
        const float ceil = dbToGain (std::min (0.0f, settings.ceilingDb));
        const float aR = msToCoef (settings.releaseMs, fs);
        const int W = L + 1;
        const size_t dqCap = dequeIdx.size();
        float minGain = 1.0f;

        for (int i = 0; i < n; ++i)
        {
            float peak = 0.0f;
            for (int c = 0; c < numCh; ++c)
                peak = std::max (peak, std::abs (ch[c][i]));
            const float req = peak > ceil ? ceil / peak : 1.0f;

            // sliding window minimum of req over the last W samples (monotonic deque)
            gReq[(size_t) pos] = req;
            while (dqHead != dqTail)
            {
                const size_t last = (dqTail + dqCap - 1) % dqCap;
                if (gReq[(size_t) (dequeIdx[last] % (uint64_t) W)] >= req) dqTail = last;
                else break;
            }
            dequeIdx[dqTail] = t;
            dqTail = (dqTail + 1) % dqCap;
            while (dequeIdx[dqHead] + (uint64_t) W <= t)
                dqHead = (dqHead + 1) % dqCap;
            const float m = gReq[(size_t) (dequeIdx[dqHead] % (uint64_t) W)];

            // instant attack, exponential release
            rState = m < rState ? m : rState + aR * (m - rState);
            if (rState > m) rState = m;

            // box average over W samples
            const float old = rBuf[(size_t) pos];
            rBuf[(size_t) pos] = rState;
            sum += (double) rState - (double) old;
            if (++sinceRecalc >= 8192)
            {
                sinceRecalc = 0;
                double s = 0.0;
                for (auto v : rBuf) s += (double) v;
                sum = s;
            }
            const float g = std::min (1.0f, (float) (sum / (double) W));
            minGain = std::min (minGain, g);

            for (int c = 0; c < numCh; ++c)
            {
                auto& d = delay[(size_t) c];
                const float delayed = d[(size_t) dpos];
                d[(size_t) dpos] = ch[c][i];
                ch[c][i] = std::clamp (delayed * g, -ceil, ceil);
            }

            if (++dpos >= L) dpos = 0;
            if (++pos >= W) pos = 0;
            ++t;
        }
        meter.push (gainToDb (minGain));
    }

    GainReductionMeter meter;

private:
    double fs = 48000.0;
    int L = 72;
    LimiterSettings settings;
    std::array<std::vector<float>, 2> delay;
    std::vector<float> gReq, rBuf;
    std::vector<uint64_t> dequeIdx;
    size_t dqHead = 0, dqTail = 0;
    int pos = 0, dpos = 0;
    uint64_t t = 0;
    float rState = 1.0f;
    double sum = 0.0;
    int sinceRecalc = 0;
};
} // namespace ns
