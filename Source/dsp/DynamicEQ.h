// Narrator Suite - 8 band dynamic equalizer
#pragma once

#include "SVF.h"
#include <atomic>
#include <vector>

namespace ns
{
struct EQBandSettings
{
    bool on = false;
    FilterType type = FilterType::Bell;
    float freq = 1000.0f;
    float gainDb = 0.0f;
    float q = 0.7071f;
    int slope = 1;               // index into kCutSlopes
    bool dynamic = false;
    float thresholdDb = -30.0f;
    float rangeDb = -6.0f;       // negative = cut when loud, positive = boost when loud
    float ratio = 3.0f;
    float attackMs = 5.0f;
    float releaseMs = 80.0f;
};

/** Static gain computer with soft knee, returns the (positive) amount in dB by which the
    level exceeds the threshold after the ratio is applied. */
inline float softKneeOver (float levelDb, float thresholdDb, float kneeDb, float ratio) noexcept
{
    const float over = levelDb - thresholdDb;
    const float slope = 1.0f - 1.0f / std::max (1.0f, ratio);
    if (kneeDb <= 0.0f)
        return over > 0.0f ? over * slope : 0.0f;
    if (over <= -kneeDb * 0.5f)
        return 0.0f;
    if (over < kneeDb * 0.5f)
    {
        const float t = over + kneeDb * 0.5f;
        return slope * t * t / (2.0f * kneeDb);
    }
    return over * slope;
}

class DynamicEQ
{
public:
    static constexpr int numBands = 8;
    static constexpr int maxChannels = 2;
    static constexpr int subBlock = 16;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        smoothCoef = 1.0f - std::exp (-(float) subBlock / (0.025f * (float) fs));
        mixStep = 1.0f / (0.020f * (float) fs);
        for (auto& b : bands)
        {
            b.sFreqLog = std::log (b.target.freq);
            b.sGain = 0.0f;
            b.sQ = b.target.q;
            b.activeType = b.target.type;
            b.activeSlope = b.target.slope;
            b.mix = 0.0f;
            b.cur = designBand (b.activeType, b.target.freq, b.target.q, 0.0, b.activeSlope, fs);
        }
        reset();
    }

    void reset()
    {
        for (auto& b : bands)
        {
            for (auto& s : b.st) s.reset();
            for (auto& s : b.detSt) s.reset();
            b.env = 0.0f;
            b.dynDb = 0.0f;
            b.dynDbDisplay.store (0.0f);
            b.mix = b.target.on ? 1.0f : 0.0f;
            b.activeType = b.target.type;
            b.activeSlope = b.target.slope;
            b.sFreqLog = std::log (b.target.freq);
            b.sGain = b.target.on ? b.target.gainDb : 0.0f;
            b.sQ = b.target.q;
            b.cur = designBand (b.activeType, b.target.freq, b.target.q, b.sGain, b.activeSlope, fs);
        }
        for (auto& s : listenSt) s.reset();
    }

    void setBand (int index, const EQBandSettings& s) noexcept
    {
        bands[(size_t) index].target = s;
    }

    /** -1 = no listening, otherwise band index whose region is soloed. */
    void setListenBand (int index) noexcept { listenBand = index; }

    float getDynamicGainDb (int index) const noexcept
    {
        return bands[(size_t) index].dynDbDisplay.load (std::memory_order_relaxed);
    }

    void process (float* const* channels, int numChannels, int numSamples) noexcept
    {
        numChannels = std::min (numChannels, maxChannels);

        for (int start = 0; start < numSamples; start += subBlock)
        {
            const int len = std::min (subBlock, numSamples - start);

            // ---- listen (uses the pre-EQ signal of this sub block)
            const int lb = listenBand;
            const bool listening = lb >= 0 && lb < numBands && bands[(size_t) lb].target.on;
            if (listening)
            {
                const auto& b = bands[(size_t) lb];
                FilterType lt = FilterType::BandPass;
                double lq = std::max (0.3, (double) b.target.q);
                switch (b.target.type)
                {
                    case FilterType::LowCut:
                    case FilterType::LowShelf:  lt = FilterType::HighCut; lq = 0.7071; break;
                    case FilterType::HighCut:
                    case FilterType::HighShelf: lt = FilterType::LowCut;  lq = 0.7071; break;
                    default: break;
                }
                const auto lc = designSVF (lt, b.target.freq, lq, 0.0, fs);
                for (int ch = 0; ch < numChannels; ++ch)
                    for (int i = 0; i < len; ++i)
                        listenBuf[(size_t) ch][(size_t) i] = listenSt[(size_t) ch].process (lc, channels[ch][start + i]);
            }

            // ---- detectors (pre-EQ signal)
            for (auto& b : bands)
            {
                if (! (b.target.on && b.target.dynamic && typeHasGain (b.activeType)) )
                {
                    b.env = 0.0f;
                    continue;
                }

                FilterType dt = FilterType::BandPass;
                double dq = std::max (0.3, (double) b.sQ);
                if (b.activeType == FilterType::LowShelf)  { dt = FilterType::HighCut; dq = 0.7071; }
                if (b.activeType == FilterType::HighShelf) { dt = FilterType::LowCut;  dq = 0.7071; }
                const auto dc = designSVF (dt, std::exp (b.sFreqLog), dq, 0.0, fs);

                const float aA = 1.0f - std::exp (-1.0f / (std::max (0.05f, b.target.attackMs) * 0.001f * (float) fs));
                const float aR = 1.0f - std::exp (-1.0f / (std::max (1.0f, b.target.releaseMs) * 0.001f * (float) fs));

                for (int i = 0; i < len; ++i)
                {
                    float x = 0.0f;
                    for (int ch = 0; ch < numChannels; ++ch)
                        x = std::max (x, std::abs (b.detSt[(size_t) ch].process (dc, channels[ch][start + i])));
                    b.env += (x > b.env ? aA : aR) * (x - b.env);
                }
            }

            // ---- filters in series
            for (auto& b : bands)
            {
                const bool wantOn = b.target.on;
                const bool typeChanged = (b.target.type != b.activeType) || (b.target.slope != b.activeSlope && typeIsCut (b.target.type));

                if (b.mix <= 0.0f && (! wantOn || typeChanged))
                {
                    // fully off: adopt any new type, keep smoothers at target so it fades in cleanly
                    b.activeType = b.target.type;
                    b.activeSlope = b.target.slope;
                    b.sFreqLog = std::log (b.target.freq);
                    b.sQ = b.target.q;
                    b.sGain = b.target.gainDb;
                    b.dynDb = 0.0f;
                    b.dynDbDisplay.store (0.0f, std::memory_order_relaxed);
                    b.cur = designBand (b.activeType, std::exp (b.sFreqLog), b.sQ, b.sGain, b.activeSlope, fs);
                    for (auto& s : b.st) s.reset();
                    if (! wantOn)
                        continue;
                }

                const float mixTarget = (wantOn && ! typeChanged) ? 1.0f : 0.0f;

                // smooth parameters
                b.sFreqLog += smoothCoef * (std::log (b.target.freq) - b.sFreqLog);
                b.sQ += smoothCoef * (b.target.q - b.sQ);
                b.sGain += smoothCoef * (b.target.gainDb - b.sGain);

                // dynamic gain
                float dyn = 0.0f;
                if (b.target.dynamic && typeHasGain (b.activeType))
                {
                    const float envDb = gainToDb (b.env);
                    const float amount = softKneeOver (envDb, b.target.thresholdDb, 6.0f, b.target.ratio);
                    const float range = b.target.rangeDb;
                    dyn = range < 0.0f ? -std::min (-range, amount) : std::min (range, amount);
                }
                b.dynDb = dyn;
                b.dynDbDisplay.store (dyn, std::memory_order_relaxed);

                const auto next = designBand (b.activeType, std::exp (b.sFreqLog), b.sQ,
                                              typeHasGain (b.activeType) ? (double) (b.sGain + dyn) : 0.0,
                                              b.activeSlope, fs);

                const float invLen = 1.0f / (float) len;
                for (int i = 0; i < len; ++i)
                {
                    const auto d = BandFilterDesign::lerp (b.cur, next, (float) (i + 1) * invLen);
                    if (b.mix < mixTarget)      b.mix = std::min (mixTarget, b.mix + mixStep);
                    else if (b.mix > mixTarget) b.mix = std::max (mixTarget, b.mix - mixStep);

                    for (int ch = 0; ch < numChannels; ++ch)
                    {
                        float& x = channels[ch][start + i];
                        const float y = b.st[(size_t) ch].process (d, x);
                        x += b.mix * (y - x);
                    }
                }
                b.cur = next;
                for (auto& s : b.st) s.snapToZero();
            }

            if (listening)
                for (int ch = 0; ch < numChannels; ++ch)
                    for (int i = 0; i < len; ++i)
                        channels[ch][start + i] = listenBuf[(size_t) ch][(size_t) i];
        }
    }

    /** Magnitude (dB) of the band as currently set by the parameters, including the
        given dynamic offset.  Used by the editor. */
    static double bandMagnitudeDb (const EQBandSettings& s, double dynDb, double freq, double fs) noexcept
    {
        if (! s.on)
            return 0.0;
        const auto d = designBand (s.type, s.freq, s.q, typeHasGain (s.type) ? s.gainDb + dynDb : 0.0, s.slope, fs);
        return d.magnitudeDb (freq, fs);
    }

private:
    struct Band
    {
        EQBandSettings target;
        float sFreqLog = std::log (1000.0f), sGain = 0.0f, sQ = 0.7071f;
        float mix = 0.0f;
        FilterType activeType = FilterType::Bell;
        int activeSlope = 1;
        BandFilterDesign cur;
        std::array<BandFilterState, maxChannels> st {};
        std::array<SVFState, maxChannels> detSt {};
        float env = 0.0f;
        float dynDb = 0.0f;
        std::atomic<float> dynDbDisplay { 0.0f };
    };

    double fs = 48000.0;
    float smoothCoef = 0.1f;
    float mixStep = 0.001f;
    std::array<Band, numBands> bands;
    int listenBand = -1;
    std::array<SVFState, maxChannels> listenSt {};
    std::array<std::array<float, subBlock>, maxChannels> listenBuf {};
};
} // namespace ns
