// Offline DSP verification for Narrator Suite (no JUCE needed)
#include "../Source/dsp/DynamicEQ.h"
#include "../Source/dsp/ResonanceSuppressor.h"
#include "../Source/dsp/Dynamics.h"
#include "../Source/dsp/Loudness.h"
#include "../Source/dsp/FFT.h"
#include <cstdio>
#include <random>
#include <chrono>

using namespace ns;
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("  FAIL: "); std::printf(__VA_ARGS__); std::printf("\n"); } else { std::printf("  ok:   "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static double sineLevelDb (const std::vector<float>& x, double f, double fs, size_t start, size_t len)
{
    // amplitude of a sine at frequency f via correlation
    double re = 0, im = 0;
    for (size_t i = 0; i < len; ++i)
    {
        const double w = 2 * kPi * f * (double) i / fs;
        re += x[start + i] * std::cos (w);
        im += x[start + i] * std::sin (w);
    }
    const double amp = 2.0 * std::sqrt (re * re + im * im) / (double) len;
    return 20 * std::log10 (amp + 1e-30);
}

static void testEQ (double fs)
{
    std::printf("[EQ @ %.0f Hz]\n", fs);
    DynamicEQ eq;
    EQBandSettings b[4];
    b[0].on = true; b[0].type = FilterType::Bell;      b[0].freq = 1000;  b[0].gainDb = 6;  b[0].q = 1.0f;
    b[1].on = true; b[1].type = FilterType::LowCut;    b[1].freq = 100;   b[1].slope = 3;   b[1].q = 0.7071f;
    b[2].on = true; b[2].type = FilterType::HighShelf; b[2].freq = 8000;  b[2].gainDb = -4; b[2].q = 0.7071f;
    b[3].on = true; b[3].type = FilterType::HighCut;   b[3].freq = 15000; b[3].slope = 2;   b[3].q = 1.2f;
    for (int i = 0; i < 4; ++i) eq.setBand (i, b[i]);
    eq.prepare (fs);

    const int N = 1 << 16;
    std::vector<float> x ((size_t) N, 0.0f);
    x[0] = 1.0f;
    float* chans[1] = { x.data() };
    eq.process (chans, 1, N);

    FFT fft; fft.prepare (16);
    std::vector<FFT::cpx> spec ((size_t) N);
    for (int i = 0; i < N; ++i) spec[(size_t) i] = x[(size_t) i];
    fft.perform (spec.data(), false);

    double maxErr = 0; double worstF = 0;
    for (double f : { 30.0, 60.0, 100.0, 150.0, 300.0, 700.0, 1000.0, 1500.0, 3000.0, 6000.0, 8000.0, 10000.0, 14000.0, 18000.0 })
    {
        if (f > fs * 0.45) continue;
        const int k = (int) std::round (f * N / fs);
        const double fk = (double) k * fs / N;
        double expected = 0;
        for (int i = 0; i < 4; ++i) expected += DynamicEQ::bandMagnitudeDb (b[i], 0.0, fk, fs);
        const double measured = 20 * std::log10 (std::abs (spec[(size_t) k]));
        const double err = std::abs (measured - expected);
        if (err > maxErr) { maxErr = err; worstF = f; }
    }
    CHECK (maxErr < 0.05, "processed response matches drawn curve (max err %.4f dB at %.0f Hz)", maxErr, worstF);

    // spot checks of the analytic design
    const double g1k = DynamicEQ::bandMagnitudeDb (b[0], 0, 1000, fs);
    CHECK (std::abs (g1k - 6.0) < 0.01, "bell gain at centre = %.3f dB", g1k);
    const double lc = DynamicEQ::bandMagnitudeDb (b[1], 0, 100, fs);
    CHECK (std::abs (lc + 3.01) < 0.05, "24 dB/oct low cut -3 dB at fc: %.3f dB", lc);
    const double lc50 = DynamicEQ::bandMagnitudeDb (b[1], 0, 50, fs);
    CHECK (std::abs (lc50 + 24.1) < 0.6, "24 dB/oct low cut one octave below: %.2f dB", lc50);
    const double hs = DynamicEQ::bandMagnitudeDb (b[2], 0, fs * 0.45, fs);
    CHECK (hs < -3.5 && hs > -4.5, "high shelf plateau: %.2f dB", hs);
}

static void testDynamicBand()
{
    std::printf("[EQ dynamic band]\n");
    const double fs = 48000;
    DynamicEQ eq;
    EQBandSettings b;
    b.on = true; b.type = FilterType::Bell; b.freq = 3000; b.gainDb = 0; b.q = 2;
    b.dynamic = true; b.thresholdDb = -30; b.rangeDb = -9; b.ratio = 4; b.attackMs = 2; b.releaseMs = 50;
    eq.setBand (0, b);
    eq.prepare (fs);
    const int n = (int) fs;
    std::vector<float> x ((size_t) n);
    for (int i = 0; i < n; ++i) x[(size_t) i] = (float) (0.3 * std::sin (2 * kPi * 3000 * i / fs)); // -10.5 dBFS
    float* c[1] = { x.data() };
    eq.process (c, 1, n);
    const double lvl = sineLevelDb (x, 3000, fs, (size_t) n / 2, (size_t) n / 2);
    const double in = 20 * std::log10 (0.3);
    CHECK (std::abs ((lvl - in) + 9.0) < 0.5, "loud 3 kHz tone reduced by full range: %.2f dB", lvl - in);
    CHECK (std::abs (eq.getDynamicGainDb (0) + 9.0) < 0.1, "reported dynamic gain %.2f dB", eq.getDynamicGainDb (0));

    // quiet tone below threshold is untouched
    eq.reset();
    for (int i = 0; i < n; ++i) x[(size_t) i] = (float) (0.003 * std::sin (2 * kPi * 3000 * i / fs)); // -50 dBFS
    eq.process (c, 1, n);
    const double lvl2 = sineLevelDb (x, 3000, fs, (size_t) n / 2, (size_t) n / 2);
    CHECK (std::abs (lvl2 - 20 * std::log10 (0.003)) < 0.1, "quiet tone unchanged: %.3f dB change", lvl2 - 20 * std::log10 (0.003));
}

static void testResonance()
{
    std::printf("[Resonance suppressor]\n");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (int q = 0; q < 3; ++q)
        {
            ResonanceSuppressor r;
            r.prepare (fs, q);
            ResonanceSettings s; s.depthDb = 0.0f;
            r.setSettings (s);
            const int N = r.getLatencySamples();
            const int n = 30000;
            std::vector<float> L ((size_t) n), R ((size_t) n), L0, R0;
            std::mt19937 rng (1); std::normal_distribution<float> nd (0.0f, 0.2f);
            for (int i = 0; i < n; ++i) { L[(size_t) i] = nd (rng); R[(size_t) i] = nd (rng); }
            L0 = L; R0 = R;
            float* c[2] = { L.data(), R.data() };
            // odd block sizes
            int pos = 0; int bs[] = { 1, 7, 64, 333, 512, 1000 }; int bi = 0;
            while (pos < n) { int len = std::min (bs[bi++ % 6], n - pos); float* cc[2] = { c[0] + pos, c[1] + pos }; r.process (cc, 2, len); pos += len; }
            double err = 0;
            for (int i = N; i < n; ++i) err = std::max (err, (double) std::abs (L[(size_t) i] - L0[(size_t) (i - N)]) + std::abs (R[(size_t) i] - R0[(size_t) (i - N)]));
            CHECK (err < 2e-5, "fs %.0f q%d: depth 0 is transparent, latency %d (max err %.2g)", fs, q, N, err);
        }

    // resonance reduction: noise + a strong narrow resonance at 3 kHz
    const double fs = 48000;
    ResonanceSuppressor r;
    r.prepare (fs, 1);
    ResonanceSettings s; s.depthDb = 12; s.sensitivity = 6; s.sharpness = 6; s.attackMs = 5; s.releaseMs = 60;
    r.setSettings (s);
    const int n = (int) fs * 3;
    std::vector<float> x ((size_t) n), orig;
    std::mt19937 rng (2); std::normal_distribution<float> nd (0.0f, 0.03f);
    // pink-ish noise via simple filter + resonance sine
    float lp = 0;
    for (int i = 0; i < n; ++i)
    {
        lp = 0.9f * lp + 0.1f * nd (rng);
        x[(size_t) i] = nd (rng) * 0.3f + lp + (float) (0.1 * std::sin (2 * kPi * 3000 * i / fs));
    }
    orig = x;
    float* c[1] = { x.data() };
    r.process (c, 1, n);
    const int N = r.getLatencySamples();
    const double before = sineLevelDb (orig, 3000, fs, (size_t) fs, (size_t) fs);
    const double after = sineLevelDb (x, 3000, fs, (size_t) fs + (size_t) N, (size_t) fs);
    CHECK (before - after > 4.0, "3 kHz resonance attenuated by %.1f dB (depth 12)", before - after);
    CHECK (r.getMaxReductionDb() <= 12.01f, "max reduction respects depth (%.2f dB)", r.getMaxReductionDb());

    // plain noise (no resonance) should pass nearly unchanged
    {
        ResonanceSuppressor rn; rn.prepare (fs, 1); rn.setSettings (s);
        std::vector<float> w ((size_t) n), w0;
        float lp2 = 0;
        for (int i = 0; i < n; ++i) { lp2 = 0.95f * lp2 + 0.05f * nd (rng); w[(size_t) i] = nd (rng) * 0.5f + lp2 * 3.0f; }
        w0 = w;
        float* cw[1] = { w.data() };
        rn.process (cw, 1, n);
        double e0 = 0, e1 = 0;
        for (size_t i = (size_t) fs; i < (size_t) (2 * fs); ++i) { e0 += (double) w0[i] * w0[i]; e1 += (double) w[i + (size_t) N] * w[i + (size_t) N]; }
        const double d = 10 * std::log10 (e1 / e0);
        CHECK (d > -1.0, "coloured noise without resonances: level change %.2f dB", d);
    }

    // harmonic "voices" (smooth spectral envelope) should be touched only a little
    for (double f0 : { 110.0, 220.0 })
    {
        ResonanceSuppressor r2; r2.prepare (fs, 1); r2.setSettings (s);
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            double acc = 0;
            for (int h = 1; h <= 120; ++h) { const double f = f0 * h; if (f > 20000) break; acc += (0.2 / h) * std::sin (2 * kPi * f * i / fs + h * 0.7); }
            v[(size_t) i] = (float) acc;
        }
        std::vector<float> v0 = v;
        float* cv[1] = { v.data() };
        r2.process (cv, 1, n);
        double maxH = 0, maxF = 0;
        for (int h = 2; h <= 120; ++h)
        {
            const double f = f0 * h; if (f > 11000) break;
            const double d = sineLevelDb (v0, f, fs, (size_t) fs, (size_t) fs) - sineLevelDb (v, f, fs, (size_t) fs + (size_t) N, (size_t) fs);
            if (d > maxH) { maxH = d; maxF = f; }
        }
        CHECK (maxH < 1.5, "voice-like harmonics f0=%.0f Hz: max harmonic reduction %.2f dB (at %.0f Hz)", f0, maxH, maxF);
    }

    // steep filter edges (48 dB/oct cuts at 180 Hz and 7 kHz) must not look like resonances
    {
        ResonanceSuppressor r4; r4.prepare (fs, 1);
        ResonanceSettings s4 = s; s4.depthDb = 10; s4.sensitivity = 7; s4.lowHz = 100; s4.highHz = 16000; r4.setSettings (s4);
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i) { double acc = 0; for (int h = 1; h <= 180; ++h) { const double f = 115.0 * h; if (f > 20000) break; acc += (0.2 / h) * std::sin (2 * kPi * f * i / fs + h * 0.4); } v[(size_t) i] = (float) acc; }
        DynamicEQ ceq; EQBandSettings hc; hc.on = true; hc.type = FilterType::HighCut; hc.freq = 7000; hc.slope = 5; ceq.setBand (0, hc);
        EQBandSettings lcut; lcut.on = true; lcut.type = FilterType::LowCut; lcut.freq = 180; lcut.slope = 5; ceq.setBand (1, lcut); ceq.prepare (fs);
        float* cv[1] = { v.data() }; ceq.process (cv, 1, n);
        std::vector<float> v0 = v;
        r4.process (cv, 1, n);
        double maxH = 0, maxF = 0;
        for (int h = 2; h <= 180; ++h)
        {
            const double f = 115.0 * h; if (f > 9000) break;
            const double d = sineLevelDb (v0, f, fs, (size_t) fs, (size_t) fs) - sineLevelDb (v, f, fs, (size_t) fs + (size_t) N, (size_t) fs);
            if (d > maxH) { maxH = d; maxF = f; }
        }
        CHECK (maxH < 2.0, "steep EQ edges (sensitivity 7, range 100 Hz-16 kHz): max reduction %.2f dB (at %.0f Hz)", maxH, maxF);
    }

    // a voice with a nasty +9 dB resonance (Q 6) at 3.2 kHz: the resonance is tamed, the rest is not
    {
        ResonanceSuppressor r3; r3.prepare (fs, 1);
        ResonanceSettings s3 = s; s3.depthDb = 8; s3.sensitivity = 5; s3.sharpness = 5; r3.setSettings (s3);
        const double f0 = 120.0;
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            double acc = 0;
            for (int h = 1; h <= 150; ++h) { const double f = f0 * h; if (f > 20000) break; acc += (0.2 / h) * std::sin (2 * kPi * f * i / fs + h * 1.3); }
            v[(size_t) i] = (float) acc;
        }
        DynamicEQ peq; EQBandSettings pb; pb.on = true; pb.type = FilterType::Bell; pb.freq = 3200; pb.gainDb = 9; pb.q = 6; peq.setBand (0, pb); peq.prepare (fs);
        float* cv[1] = { v.data() }; peq.process (cv, 1, n);
        std::vector<float> v0 = v;
        r3.process (cv, 1, n);
        auto red = [&] (double f) { return sineLevelDb (v0, f, fs, (size_t) fs, (size_t) fs) - sineLevelDb (v, f, fs, (size_t) fs + (size_t) N, (size_t) fs); };
        const double atRes = red (3240.0);
        double far = 0; for (double f : { 600.0, 1200.0, 1800.0, 6000.0, 8400.0 }) far = std::max (far, std::abs (red (f)));
        CHECK (atRes > 3.0, "voice with +9 dB resonance: reduced by %.2f dB at the resonance", atRes);
        CHECK (far < 1.0, "voice with resonance: rest of the spectrum changed by at most %.2f dB", far);
    }
}

static void testLimiter()
{
    std::printf("[Limiter]\n");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Limiter l; l.prepare (fs);
        LimiterSettings s; s.ceilingDb = -3; s.releaseMs = 50; l.setSettings (s);
        const int n = (int) fs * 2;
        std::vector<float> a ((size_t) n), b ((size_t) n);
        std::mt19937 rng (3); std::uniform_real_distribution<float> ud (-1.0f, 1.0f);
        for (int i = 0; i < n; ++i) { float burst = (i / 3000) % 3 == 0 ? 2.5f : 0.3f; a[(size_t) i] = ud (rng) * burst; b[(size_t) i] = ud (rng) * burst * 0.5f; }
        float* c[2] = { a.data(), b.data() };
        int pos = 0;
        while (pos < n) { int len = std::min (447, n - pos); float* cc[2] = { c[0] + pos, c[1] + pos }; l.process (cc, 2, len); pos += len; }
        float mx = 0; for (int i = 0; i < n; ++i) mx = std::max (mx, std::max (std::abs (a[(size_t) i]), std::abs (b[(size_t) i])));
        const float ceil = dbToGain (-3.0f);
        CHECK (mx <= ceil * 1.000001f, "fs %.0f: max output %.5f <= ceiling %.5f", fs, mx, ceil);
        // pre-clip check: was the final safety clipper needed?  (test without clamp by checking gain smoothness is implicit)
    }
    // latency & transparency below ceiling
    Limiter l; l.prepare (48000); l.setSettings ({ -1.0f, 80.0f });
    std::vector<float> x (2000, 0.0f); x[100] = 0.5f;
    float* c[1] = { x.data() }; l.process (c, 1, 2000);
    int idx = -1; for (int i = 0; i < 2000; ++i) if (std::abs (x[(size_t) i] - 0.5f) < 1e-6f) idx = i;
    CHECK (idx == 100 + l.getLatencySamples(), "impulse below ceiling passes unchanged with latency %d (found at %d)", l.getLatencySamples(), idx - 100);
}

static void testDynamics()
{
    std::printf("[Compressor / Expander / De-esser]\n");
    const double fs = 48000; const int n = (int) fs;
    auto sine = [&] (double f, double amp) { std::vector<float> v ((size_t) n); for (int i = 0; i < n; ++i) v[(size_t) i] = (float) (amp * std::sin (2 * kPi * f * i / fs)); return v; };

    {
        Compressor c; c.prepare (fs);
        CompressorSettings s; s.thresholdDb = -20; s.ratio = 4; s.kneeDb = 0; s.attackMs = 5; s.releaseMs = 100; c.setSettings (s);
        auto x = sine (1000, std::pow (10, -10 / 20.0));
        float* ch[1] = { x.data() }; c.process (ch, 1, n);
        const double out = sineLevelDb (x, 1000, fs, (size_t) n / 2, (size_t) n / 2);
        CHECK (std::abs (out - (-17.5)) < 0.4, "compressor: -10 dB sine, thr -20, 4:1 -> %.2f dB (expected -17.5)", out);
    }
    {
        Expander e; e.prepare (fs);
        ExpanderSettings s; s.thresholdDb = -50; s.rangeDb = -12; s.ratio = 2; e.setSettings (s);
        auto x = sine (1000, std::pow (10, -60 / 20.0));
        float* ch[1] = { x.data() }; e.process (ch, 1, n);
        const double out = sineLevelDb (x, 1000, fs, (size_t) n / 2, (size_t) n / 2);
        CHECK (std::abs (out - (-70.0)) < 1.0, "expander: -60 dB tone, thr -50, 2:1 -> %.2f dB (expected about -70)", out);
        auto y = sine (1000, std::pow (10, -20 / 20.0));
        float* ch2[1] = { y.data() }; e.process (ch2, 1, n);
        const double out2 = sineLevelDb (y, 1000, fs, (size_t) n / 2, (size_t) n / 2);
        CHECK (std::abs (out2 - (-20.0)) < 0.05, "expander: loud tone passes unchanged (%.3f dB)", out2);
    }
    {
        DeEsser d; d.prepare (fs);
        DeEsserSettings s; s.freq = 6000; s.thresholdDb = -30; s.rangeDb = 8; s.splitBand = true; d.setSettings (s);
        auto x = sine (9000, std::pow (10, -10 / 20.0));
        float* ch[1] = { x.data() }; d.process (ch, 1, n);
        const double out = sineLevelDb (x, 9000, fs, (size_t) n / 2, (size_t) n / 2);
        CHECK (out < -16.0 && out > -18.5, "de-esser: loud 9 kHz sibilance reduced to %.2f dB (range 8)", out);
        d.reset();
        auto y = sine (500, std::pow (10, -10 / 20.0));
        float* ch2[1] = { y.data() }; d.process (ch2, 1, n);
        const double out2 = sineLevelDb (y, 500, fs, (size_t) n / 2, (size_t) n / 2);
        CHECK (std::abs (out2 + 10) < 0.05, "de-esser: 500 Hz voice untouched (%.3f dB)", out2);
    }
}

static void testLoudness()
{
    std::printf("[Loudness meter]\n");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        LoudnessMeter m; m.prepare (fs);
        const int n = (int) (fs * 20);
        const double amp = std::pow (10, -23 / 20.0);
        std::vector<float> a ((size_t) n);
        for (int i = 0; i < n; ++i) a[(size_t) i] = (float) (amp * std::sin (2 * kPi * 1000 * i / fs));
        const float* c[2] = { a.data(), a.data() };
        m.process (c, 2, n);
        CHECK (std::abs (m.getIntegrated() + 23.0f) < 0.1f, "fs %.0f: EBU 1 kHz stereo -23 dBFS -> I = %.2f LUFS", fs, m.getIntegrated());
        CHECK (std::abs (m.getShortTerm() + 23.0f) < 0.1f, "fs %.0f: short term %.2f LUFS", fs, m.getShortTerm());
    }
    // EBU Tech 3341 case 3 style: -36 / -23 / -36 dBFS (10 s / 60 s / 10 s) -> I = -23 LUFS
    {
        const double fs = 48000; LoudnessMeter m; m.prepare (fs);
        auto feed = [&] (double db, double sec) { const int n = (int) (fs * sec); std::vector<float> a ((size_t) n); const double amp = std::pow (10, db / 20.0); for (int i = 0; i < n; ++i) a[(size_t) i] = (float) (amp * std::sin (2 * kPi * 1000 * i / fs)); const float* c[2] = { a.data(), a.data() }; m.process (c, 2, n); };
        feed (-36, 10); feed (-23, 60); feed (-36, 10);
        CHECK (std::abs (m.getIntegrated() + 23.0f) < 0.1f, "gating test (-36/-23/-36): I = %.2f LUFS", m.getIntegrated());
    }
    // ACX RMS and noise floor
    {
        const double fs = 48000; LoudnessMeter m; m.prepare (fs);
        std::mt19937 rng (4); std::normal_distribution<float> nd (0.0f, 1.0f);
        const float noiseAmp = (float) std::pow (10, -65 / 20.0);
        const float voiceAmp = (float) std::pow (10, -20 / 20.0);
        const int n = (int) fs * 10;
        std::vector<float> a ((size_t) n);
        for (int i = 0; i < n; ++i) a[(size_t) i] = nd (rng) * noiseAmp + ((i / (int) fs) % 2 == 0 ? (float) (voiceAmp * std::sqrt (2.0) * std::sin (2 * kPi * 300 * i / fs)) : 0.0f);
        std::vector<float> zeros ((size_t) fs * 2, 0.0f);
        const float* c[1] = { a.data() }; m.process (c, 1, n);
        const float* z[1] = { zeros.data() }; m.process (z, 1, (int) zeros.size());
        CHECK (std::abs (m.getNoiseFloorDb() + 65.0f) < 1.5f, "noise floor %.2f dB (expected about -65, digital silence ignored)", m.getNoiseFloorDb());
        CHECK (std::abs (m.getTotalRmsDb() + 23.0f) < 0.6f, "total RMS %.2f dB (expected about -23)", m.getTotalRmsDb());
    }
}

static void testPerformance()
{
    std::printf("[Performance]\n");
    const double fs = 48000; const int block = 256; const int seconds = 30;
    DynamicEQ eq; Expander ex; ResonanceSuppressor rs; Compressor co; DeEsser de; Limiter li;
    for (int i = 0; i < 8; ++i) { EQBandSettings b; b.on = true; b.type = i == 0 ? FilterType::LowCut : FilterType::Bell; b.freq = 100.0f * (float) (i + 1); b.gainDb = 3; b.dynamic = i % 2 == 1; b.slope = 5; eq.setBand (i, b); }
    eq.prepare (fs); ex.prepare (fs); rs.prepare (fs, 2); co.prepare (fs); de.prepare (fs); li.prepare (fs);
    ResonanceSettings rss; rss.depthDb = 8; rs.setSettings (rss);
    std::vector<float> a (block), b (block);
    std::mt19937 rng (5); std::normal_distribution<float> nd (0.0f, 0.1f);
    const auto t0 = std::chrono::high_resolution_clock::now();
    for (int k = 0; k < seconds * (int) fs / block; ++k)
    {
        for (int i = 0; i < block; ++i) { a[(size_t) i] = nd (rng); b[(size_t) i] = nd (rng); }
        float* c[2] = { a.data(), b.data() };
        ex.process (c, 2, block); eq.process (c, 2, block); rs.process (c, 2, block);
        co.process (c, 2, block); de.process (c, 2, block); li.process (c, 2, block);
    }
    const double sec = std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
    std::printf("  full chain, stereo, 8 bands (4 dynamic, 48 dB/oct cut), resonance HQ: %.1f%% of one core (realtime factor %.0fx)\n", 100.0 * sec / seconds, seconds / sec);
}

int main()
{
    testEQ (44100); testEQ (48000); testEQ (96000);
    testDynamicBand();
    testResonance();
    testLimiter();
    testDynamics();
    testLoudness();
    testPerformance();
    std::printf("\n%s (%d failures)\n", failures == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED", failures);
    return failures == 0 ? 0 : 1;
}
