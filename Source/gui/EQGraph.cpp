#include "EQGraph.h"

namespace ns
{
EQGraph::EQGraph (NarratorSuiteProcessor& p) : proc (p), apvts (p.apvts)
{
    fft.prepare (fftOrder);
    fftBuf.resize ((size_t) fftSize);
    magDb.resize ((size_t) fftSize / 2 + 1);
    window.resize ((size_t) fftSize);
    // 4-term Blackman-Harris
    for (int i = 0; i < fftSize; ++i)
    {
        const double x = 2.0 * kPi * i / (fftSize - 1);
        window[(size_t) i] = (float) (0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2 * x) - 0.01168 * std::cos (3 * x));
    }
    for (auto* a : { &pre, &post })
        a->ring.assign ((size_t) fftSize, 0.0f);

    setMouseCursor (juce::MouseCursor::NormalCursor);
    startTimerHz (30);
}

EQGraph::~EQGraph()
{
    stopTimer();
    proc.eqListenBand.store (-1);
}

void EQGraph::setSelectedBand (int b)
{
    selected = juce::jlimit (0, numEQBands - 1, b);
    repaint();
}

//==============================================================================
juce::Rectangle<float> EQGraph::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedRight (34.0f).withTrimmedBottom (18.0f).reduced (1.0f);
}

float EQGraph::xForFreq (double f) const
{
    const auto r = plotArea();
    return r.getX() + (float) (std::log (f / minF) / std::log (maxF / minF)) * r.getWidth();
}

double EQGraph::freqForX (float x) const
{
    const auto r = plotArea();
    const double t = juce::jlimit (0.0, 1.0, (double) ((x - r.getX()) / r.getWidth()));
    return minF * std::pow (maxF / minF, t);
}

float EQGraph::yForGain (double db) const
{
    const auto r = plotArea();
    return r.getCentreY() - (float) (db / maxDb) * r.getHeight() * 0.5f * 0.92f;
}

double EQGraph::gainForY (float y) const
{
    const auto r = plotArea();
    return (double) (r.getCentreY() - y) / (r.getHeight() * 0.5 * 0.92) * maxDb;
}

float EQGraph::yForSpec (double db) const
{
    const auto r = plotArea();
    const double t = (db - specBottom) / (specTop - specBottom);
    return r.getBottom() - (float) t * r.getHeight();
}

//==============================================================================
void EQGraph::pullAnalyzer (SpectrumFifo& fifo, Analyzer& a)
{
    fifo.pull ([&a] (const float* data, int n)
    {
        a.hasData = true;
        for (int i = 0; i < n; ++i)
        {
            a.ring[(size_t) a.writePos] = data[i];
            if (++a.writePos >= (int) a.ring.size()) a.writePos = 0;
        }
    });
}

void EQGraph::computeSpectrum (Analyzer& a)
{
    const auto r = plotArea();
    const int cols = juce::jmax (2, (int) (r.getWidth() / 2.0f));
    if ((int) a.displayDb.size() != cols)
        a.displayDb.assign ((size_t) cols, (float) specBottom);

    for (int i = 0; i < fftSize; ++i)
        fftBuf[(size_t) i] = FFT::cpx (a.ring[(size_t) ((a.writePos + i) % fftSize)] * window[(size_t) i], 0.0f);
    fft.perform (fftBuf.data(), false);

    const float norm = 2.0f / ((float) fftSize * 0.35875f);
    for (int k = 0; k <= fftSize / 2; ++k)
        magDb[(size_t) k] = 20.0f * std::log10 (std::abs (fftBuf[(size_t) k]) * norm + 1.0e-9f);

    const double fs = proc.currentSampleRate.load();
    const double binHz = fs / fftSize;
    for (int c = 0; c < cols; ++c)
    {
        const double f0 = freqForX (r.getX() + (float) c * 2.0f);
        const double f1 = freqForX (r.getX() + (float) (c + 1) * 2.0f);
        double v;
        const double b0 = f0 / binHz, b1 = f1 / binHz;
        if (f0 >= fs * 0.5)
            v = specBottom;
        else if (b1 - b0 >= 1.0)
        {
            float m = -200.0f;
            for (int k = (int) std::ceil (b0); k <= (int) b1 && k <= fftSize / 2; ++k)
                m = std::max (m, magDb[(size_t) k]);
            v = m;
        }
        else
        {
            const double bc = 0.5 * (b0 + b1);
            const int k = juce::jlimit (0, fftSize / 2 - 1, (int) bc);
            const double fr = bc - k;
            v = magDb[(size_t) k] + fr * (magDb[(size_t) k + 1] - magDb[(size_t) k]);
        }
        // +4.5 dB/oct tilt (pink noise looks flat), pivot at 1 kHz
        const double fc = std::sqrt (f0 * f1);
        v += 4.5 * std::log2 (fc / 1000.0);

        float& d = a.displayDb[(size_t) c];
        d += (float) (v > d ? 0.6 : 0.12) * ((float) v - d);
    }
}

void EQGraph::timerCallback()
{
    pullAnalyzer (proc.preFifo, pre);
    pullAnalyzer (proc.postFifo, post);
    if (pre.hasData) computeSpectrum (pre);
    if (post.hasData) computeSpectrum (post);
    repaint();
}

//==============================================================================
juce::RangedAudioParameter* EQGraph::param (int band, const char* what) const
{
    return apvts.getParameter (pid::eq (band, what));
}

float EQGraph::getParam (int band, const char* what) const
{
    if (auto* p = param (band, what))
        return p->convertFrom0to1 (p->getValue());
    return 0.0f;
}

void EQGraph::setParam (int band, const char* what, float realValue)
{
    if (auto* p = param (band, what))
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
}

juce::Point<float> EQGraph::nodePosition (int, const EQBandSettings& s) const
{
    const float x = xForFreq (s.freq);
    const float y = typeHasGain (s.type) ? yForGain (juce::jlimit (-maxDb, maxDb, (double) s.gainDb)) : yForGain (0.0);
    return { x, y };
}

int EQGraph::hitTestNode (juce::Point<float> pos) const
{
    int best = -1;
    float bestD = 12.0f;
    for (int b = 0; b < numEQBands; ++b)
    {
        const auto s = proc.readBand (b);
        const float d = nodePosition (b, s).getDistanceFrom (pos) - (b == selected ? 2.0f : 0.0f) - (s.on ? 1.0f : 0.0f);
        if (d < bestD) { bestD = d; best = b; }
    }
    return best;
}

//==============================================================================
void EQGraph::resized() {}

void EQGraph::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto r = plotArea();
    const double fs = proc.currentSampleRate.load();
    const bool eqOn = apvts.getRawParameterValue (pid::eqOn)->load() > 0.5f;

    g.setColour (theme::panel);
    g.fillRoundedRectangle (bounds, 6.0f);

    // ---- grid
    g.setFont (theme::font (11.0f));
    for (double dec = 10.0; dec <= 10000.0; dec *= 10.0)
        for (int m = 1; m <= 9; ++m)
        {
            const double f = dec * m;
            if (f < minF || f > maxF) continue;
            const float x = xForFreq (f);
            g.setColour (m == 1 ? theme::grid.brighter (0.25f) : theme::grid);
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
        }
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
    {
        const float x = xForFreq (f);
        g.setColour (theme::textDim);
        const juce::String t = f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f);
        g.drawText (t, juce::Rectangle<float> (x - 20.0f, r.getBottom() + 2.0f, 40.0f, 14.0f), juce::Justification::centred);
    }
    for (int db = -24; db <= 24; db += 6)
    {
        const float y = yForGain (db);
        g.setColour (db == 0 ? theme::grid.brighter (0.45f) : theme::grid);
        g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
        g.setColour (theme::textDim);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (r.getRight() + 2.0f, y - 7.0f, 30.0f, 14.0f), juce::Justification::centredLeft);
    }

    // ---- analyzer
    auto drawSpectrum = [&] (const Analyzer& a, bool filled)
    {
        if (a.displayDb.empty()) return;
        juce::Path path;
        for (size_t c = 0; c < a.displayDb.size(); ++c)
        {
            const float x = r.getX() + (float) c * 2.0f;
            const float y = juce::jlimit (r.getY(), r.getBottom(), yForSpec (a.displayDb[c]));
            if (c == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        if (filled)
        {
            juce::Path fill (path);
            fill.lineTo (r.getX() + (float) (a.displayDb.size() - 1) * 2.0f, r.getBottom());
            fill.lineTo (r.getX(), r.getBottom());
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (theme::accent.withAlpha (0.22f), 0, r.getY(), theme::accent.withAlpha (0.03f), 0, r.getBottom(), false));
            g.fillPath (fill);
            g.setColour (theme::accent.withAlpha (0.45f));
            g.strokePath (path, juce::PathStrokeType (1.0f));
        }
        else
        {
            g.setColour (theme::textDim.withAlpha (0.35f));
            g.strokePath (path, juce::PathStrokeType (1.0f));
        }
    };
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (r.toNearestInt());
        drawSpectrum (pre, false);
        drawSpectrum (post, true);
    }

    // ---- resonance suppressor reduction
    if (apvts.getRawParameterValue (pid::rOn)->load() > 0.5f)
    {
        juce::Path line;
        const float scale = r.getHeight() * 0.35f / 20.0f;
        float maxRed = 0.0f;
        for (int i = 0; i < ResonanceSuppressor::displayPoints; ++i)
        {
            const double f = ResonanceSuppressor::displayFrequency (i);
            const float red = proc.res.getDisplayReduction (i);
            maxRed = std::max (maxRed, red);
            const float x = xForFreq (f), y = r.getY() + red * scale;
            if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
        }
        juce::Path fill (line);
        fill.lineTo (r.getRight(), r.getY());
        fill.lineTo (r.getX(), r.getY());
        fill.closeSubPath();
        g.setColour (theme::resonance.withAlpha (0.30f));
        g.fillPath (fill);
        if (maxRed > 0.05f)
        {
            g.setColour (theme::resonance.withAlpha (0.85f));
            g.strokePath (line, juce::PathStrokeType (1.2f));
        }
        g.setFont (theme::font (11.5f));
        g.drawText (U ("Rezonance: −") + juce::String (maxRed, 1) + " dB", r.reduced (8.0f, 4.0f).removeFromTop (16.0f), juce::Justification::topRight);

        // frequency range markers
        g.setColour (theme::resonance.withAlpha (0.35f));
        const float x0 = xForFreq (juce::jlimit (minF, maxF, (double) apvts.getRawParameterValue (pid::rLow)->load()));
        const float x1 = xForFreq (juce::jlimit (minF, maxF, (double) apvts.getRawParameterValue (pid::rHigh)->load()));
        const float dash[] = { 3.0f, 3.0f };
        g.drawDashedLine ({ x0, r.getY(), x0, r.getY() + 18.0f }, dash, 2, 1.0f);
        g.drawDashedLine ({ x1, r.getY(), x1, r.getY() + 18.0f }, dash, 2, 1.0f);
    }

    // ---- EQ curves
    std::array<EQBandSettings, numEQBands> bands;
    std::array<BandFilterDesign, numEQBands> statDesign, dynDesign;
    bool anyDyn = false;
    for (int b = 0; b < numEQBands; ++b)
    {
        bands[(size_t) b] = proc.readBand (b);
        const auto& s = bands[(size_t) b];
        const float dyn = (s.on && s.dynamic && typeHasGain (s.type)) ? proc.eq.getDynamicGainDb (b) : 0.0f;
        if (std::abs (dyn) > 0.01f) anyDyn = true;
        statDesign[(size_t) b] = designBand (s.type, s.freq, s.q, typeHasGain (s.type) ? s.gainDb : 0.0, s.slope, fs);
        dynDesign[(size_t) b] = designBand (s.type, s.freq, s.q, typeHasGain (s.type) ? s.gainDb + dyn : 0.0, s.slope, fs);
    }

    const float step = 2.0f;
    const float xEnd = juce::jmin (r.getRight(), xForFreq (fs * 0.499));
    auto curvePath = [&] (auto&& dbAt)
    {
        juce::Path path;
        bool first = true;
        for (float x = r.getX(); x <= xEnd; x += step)
        {
            const double f = freqForX (x);
            const float y = juce::jlimit (r.getY() - 2.0f, r.getBottom() + 2.0f, yForGain (dbAt (f)));
            if (first) { path.startNewSubPath (x, y); first = false; } else path.lineTo (x, y);
        }
        return path;
    };

    juce::Graphics::ScopedSaveState clipState (g);
    g.reduceClipRegion (r.toNearestInt());

    // selected band area
    {
        const auto& s = bands[(size_t) selected];
        if (s.on)
        {
            auto path = curvePath ([&] (double f) { return dynDesign[(size_t) selected].magnitudeDb (f, fs); });
            juce::Path fill (path);
            fill.lineTo (xEnd, yForGain (0));
            fill.lineTo (r.getX(), yForGain (0));
            fill.closeSubPath();
            g.setColour (theme::bandColour (selected).withAlpha (0.16f));
            g.fillPath (fill);
            g.setColour (theme::bandColour (selected).withAlpha (0.6f));
            g.strokePath (path, juce::PathStrokeType (1.0f));
        }
    }

    auto totalDb = [&] (const std::array<BandFilterDesign, numEQBands>& d, double f)
    {
        double sum = 0.0;
        for (int b = 0; b < numEQBands; ++b)
            if (bands[(size_t) b].on) sum += d[(size_t) b].magnitudeDb (f, fs);
        return sum;
    };

    const float curveAlpha = eqOn ? 1.0f : 0.35f;
    if (anyDyn)
    {
        auto stat = curvePath ([&] (double f) { return totalDb (statDesign, f); });
        g.setColour (theme::text.withAlpha (0.35f * curveAlpha));
        g.strokePath (stat, juce::PathStrokeType (1.2f));
    }
    auto total = curvePath ([&] (double f) { return totalDb (dynDesign, f); });
    g.setColour (theme::text.withAlpha (0.95f * curveAlpha));
    g.strokePath (total, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // ---- nodes
    for (int pass = 0; pass < 2; ++pass)
        for (int b = 0; b < numEQBands; ++b)
        {
            const auto& s = bands[(size_t) b];
            if ((pass == 0) == s.on) continue;  // draw "off" nodes first
            const auto pos = nodePosition (b, s);
            const auto col = theme::bandColour (b);
            const float rad = (b == selected || b == hover) ? 9.0f : 7.5f;

            if (s.on && s.dynamic && typeHasGain (s.type))
            {
                const float y0 = pos.y;
                const float y1 = yForGain (juce::jlimit (-maxDb, maxDb, (double) (s.gainDb + s.rangeDb)));
                g.setColour (col.withAlpha (0.55f));
                g.drawLine (pos.x, y0, pos.x, y1, 2.0f);
                const float yd = yForGain (juce::jlimit (-maxDb, maxDb, (double) (s.gainDb + proc.eq.getDynamicGainDb (b))));
                g.setColour (col);
                g.fillRect (pos.x - 6.0f, yd - 1.5f, 12.0f, 3.0f);
            }

            if (s.on)
            {
                g.setColour (col.withAlpha (eqOn ? 1.0f : 0.5f));
                g.fillEllipse (pos.x - rad, pos.y - rad, rad * 2, rad * 2);
                g.setColour (juce::Colours::black.withAlpha (0.75f));
                g.setFont (theme::font (11.0f, true));
                g.drawText (juce::String (b + 1), juce::Rectangle<float> (pos.x - rad, pos.y - rad, rad * 2, rad * 2), juce::Justification::centred);
            }
            else
            {
                g.setColour (col.withAlpha (b == hover || b == selected ? 0.7f : 0.3f));
                g.drawEllipse (pos.x - rad + 1, pos.y - rad + 1, rad * 2 - 2, rad * 2 - 2, 1.5f);
                g.setFont (theme::font (10.0f));
                g.drawText (juce::String (b + 1), juce::Rectangle<float> (pos.x - rad, pos.y - rad, rad * 2, rad * 2), juce::Justification::centred);
            }
            if (b == selected)
            {
                g.setColour (theme::text.withAlpha (0.9f));
                g.drawEllipse (pos.x - rad - 3, pos.y - rad - 3, (rad + 3) * 2, (rad + 3) * 2, 1.2f);
            }
        }

    // ---- readout for hovered / dragged band
    const int info = dragging >= 0 ? dragging : hover;
    if (info >= 0)
    {
        const auto& s = bands[(size_t) info];
        const auto pos = nodePosition (info, s);
        juce::String t = juce::String (info + 1) + ": ";
        t << (s.freq >= 1000.0f ? juce::String (s.freq / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (s.freq)) + " Hz");
        if (typeHasGain (s.type)) t << "   " << (s.gainDb > 0 ? "+" : "") << juce::String (s.gainDb, 1) << " dB";
        t << "   Q " << juce::String (s.q, 2);
        if (! s.on) t << U ("   (vypnuto)");
        g.setFont (theme::font (12.0f));
        const float w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), t) + 14.0f;
        auto box = juce::Rectangle<float> (pos.x + 14.0f, pos.y - 30.0f, w, 20.0f);
        if (box.getRight() > r.getRight()) box.setX (pos.x - 14.0f - w);
        if (box.getY() < r.getY()) box.setY (pos.y + 12.0f);
        g.setColour (theme::panel2.withAlpha (0.92f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (theme::bandColour (info));
        g.drawRoundedRectangle (box, 4.0f, 1.0f);
        g.setColour (theme::text);
        g.drawText (t, box, juce::Justification::centred);
    }

    if (listening)
    {
        g.setColour (theme::warn);
        g.setFont (theme::font (12.0f, true));
        g.drawText (U ("POSLECH PÁSMA ") + juce::String (dragging + 1), r.reduced (8.0f, 4.0f).removeFromTop (16.0f), juce::Justification::topLeft);
    }
    else if (! eqOn)
    {
        g.setColour (theme::textDim);
        g.setFont (theme::font (12.0f));
        g.drawText (U ("EQ je vypnutý"), r.reduced (8.0f, 4.0f).removeFromTop (16.0f), juce::Justification::topLeft);
    }
}

//==============================================================================
void EQGraph::mouseMove (const juce::MouseEvent& e)
{
    const int h = hitTestNode (e.position);
    if (h != hover)
    {
        hover = h;
        setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void EQGraph::mouseExit (const juce::MouseEvent&)
{
    hover = -1;
    repaint();
}

void EQGraph::mouseDown (const juce::MouseEvent& e)
{
    const int h = hitTestNode (e.position);

    if (e.mods.isPopupMenu())
    {
        if (h >= 0)
        {
            setSelectedBand (h);
            if (onBandSelected) onBandSelected (h);
            showBandMenu (h);
        }
        return;
    }

    if (h < 0)
        return;

    setSelectedBand (h);
    if (onBandSelected) onBandSelected (h);

    dragging = h;
    fineDrag = e.mods.isShiftDown();
    dragStartPos = e.position;
    dragStartFreq = getParam (h, "Freq");
    dragStartGain = getParam (h, "Gain");
    if (auto* p = param (h, "Freq")) p->beginChangeGesture();
    if (auto* p = param (h, "Gain")) p->beginChangeGesture();

    if (e.mods.isAltDown() && getParam (h, "On") > 0.5f)
    {
        listening = true;
        proc.eqListenBand.store (h);
    }
}

void EQGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0)
        return;

    const float scale = e.mods.isShiftDown() ? 0.2f : 1.0f;
    const auto delta = (e.position - dragStartPos) * scale;
    const float newX = xForFreq (dragStartFreq) + delta.x;
    const float newY = yForGain (dragStartGain) + delta.y;

    setParam (dragging, "Freq", (float) juce::jlimit (minF, maxF, freqForX (newX)));
    const auto type = (FilterType) (int) getParam (dragging, "Type");
    if (typeHasGain (type))
    {
        float gdb = (float) juce::jlimit (-maxDb, maxDb, gainForY (newY));
        if (std::abs (gdb) < 0.25f && ! e.mods.isShiftDown()) gdb = 0.0f;  // snap to 0 dB
        setParam (dragging, "Gain", gdb);
    }
    if (getParam (dragging, "On") < 0.5f)
        setParam (dragging, "On", 1.0f);
}

void EQGraph::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0)
    {
        if (auto* p = param (dragging, "Freq")) p->endChangeGesture();
        if (auto* p = param (dragging, "Gain")) p->endChangeGesture();
    }
    dragging = -1;
    if (listening)
    {
        listening = false;
        proc.eqListenBand.store (-1);
    }
    repaint();
}

void EQGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int h = hitTestNode (e.position);
    if (h >= 0)
    {
        setParam (h, "On", getParam (h, "On") > 0.5f ? 0.0f : 1.0f);
        return;
    }

    // create a new band at the mouse position: first switched-off band
    for (int b = 0; b < numEQBands; ++b)
    {
        if (getParam (b, "On") > 0.5f)
            continue;
        const double f = freqForX (e.position.x);
        setParam (b, "Type", (float) (int) FilterType::Bell);
        setParam (b, "Freq", (float) f);
        setParam (b, "Gain", (float) juce::jlimit (-maxDb, maxDb, gainForY (e.position.y)));
        setParam (b, "Q", 1.0f);
        setParam (b, "On", 1.0f);
        setSelectedBand (b);
        if (onBandSelected) onBandSelected (b);
        return;
    }
}

void EQGraph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    int b = hitTestNode (e.position);
    if (b < 0)
        return;
    const float q = getParam (b, "Q");
    const float delta = (w.deltaY != 0.0f ? w.deltaY : w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
    const float newQ = juce::jlimit (0.1f, 30.0f, q * std::pow (1.25f, delta * 4.0f));
    if (auto* p = param (b, "Q"))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (newQ));
        p->endChangeGesture();
    }
}

void EQGraph::showBandMenu (int band)
{
    juce::PopupMenu m;
    const bool on = getParam (band, "On") > 0.5f;
    const int type = (int) getParam (band, "Type");
    const int slope = (int) getParam (band, "Slope");
    const bool dyn = getParam (band, "Dyn") > 0.5f;

    m.addSectionHeader (U ("Pásmo ") + juce::String (band + 1));
    m.addItem (1, on ? U ("Vypnout pásmo") : U ("Zapnout pásmo"));
    juce::PopupMenu types;
    const auto names = filterTypeNames();
    for (int i = 0; i < names.size(); ++i)
        types.addItem (100 + i, names[i], true, i == type);
    m.addSubMenu (U ("Typ filtru"), types);
    if (typeIsCut ((FilterType) type))
    {
        juce::PopupMenu slopes;
        const auto sn = slopeNames();
        for (int i = 0; i < sn.size(); ++i)
            slopes.addItem (200 + i, sn[i], true, i == slope);
        m.addSubMenu (U ("Strmost"), slopes);
    }
    if (typeHasGain ((FilterType) type))
        m.addItem (2, U ("Dynamický režim"), true, dyn);
    m.addSeparator();
    m.addItem (3, U ("Vynulovat zisk"));
    m.addItem (4, U ("Obnovit výchozí nastavení pásma"));

    juce::Component::SafePointer<EQGraph> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                     [safe, band] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& self = *safe;
        if (r == 1) self.setParam (band, "On", self.getParam (band, "On") > 0.5f ? 0.0f : 1.0f);
        else if (r == 2) self.setParam (band, "Dyn", self.getParam (band, "Dyn") > 0.5f ? 0.0f : 1.0f);
        else if (r == 3) self.setParam (band, "Gain", 0.0f);
        else if (r == 4)
        {
            for (auto* w : { "Type", "Freq", "Gain", "Q", "Slope", "Dyn", "Thr", "Range", "Ratio", "Att", "Rel" })
                if (auto* p = self.param (band, w))
                    p->setValueNotifyingHost (p->getDefaultValue());
        }
        else if (r >= 100 && r < 200) self.setParam (band, "Type", (float) (r - 100));
        else if (r >= 200) self.setParam (band, "Slope", (float) (r - 200));
        self.repaint();
    });
}
} // namespace ns
