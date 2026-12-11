#pragma once

#include "../PluginProcessor.h"
#include "Controls.h"

namespace ns
{
/** Vertical peak + RMS bars for one or two channels with peak hold. */
class LevelBars : public juce::Component
{
public:
    LevelBars (LevelMeter& m, juce::String title) : meter (m), caption (std::move (title)) {}

    void update()
    {
        const int n = juce::jlimit (1, 2, meter.getNumChannels());
        numCh = n;
        const double now = juce::Time::getMillisecondCounterHiRes();
        for (int c = 0; c < n; ++c)
        {
            const float pk = gainToDb (meter.readPeakAndReset (c), -100.0f);
            const float rms = gainToDb (meter.getRms (c), -100.0f);
            auto& s = st[(size_t) c];
            s.peak = pk > s.peak ? pk : s.peak - 1.2f;
            s.rms = rms;
            if (pk >= s.hold || now - s.holdTime > 1500.0) { s.hold = pk; s.holdTime = now; }
            if (pk > s.maxPeak) s.maxPeak = pk;
        }
        repaint();
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        for (auto& s : st) s.maxPeak = -100.0f;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (theme::textDim);
        g.setFont (theme::font (11.5f, true));
        g.drawText (caption, r.removeFromTop (16.0f), juce::Justification::centred);

        const float maxPk = juce::jmax (st[0].maxPeak, numCh > 1 ? st[1].maxPeak : -100.0f);
        auto txt = r.removeFromBottom (16.0f);
        g.setColour (maxPk > -0.1f ? theme::bad : theme::text);
        g.setFont (theme::font (11.5f));
        g.drawText (maxPk > -99.0f ? juce::String (maxPk, 1) : juce::String ("-inf"), txt, juce::Justification::centred);

        const float gap = 3.0f;
        const float w = (r.getWidth() - gap * (float) (numCh - 1)) / (float) numCh;
        for (int c = 0; c < numCh; ++c)
        {
            auto bar = juce::Rectangle<float> (r.getX() + (float) c * (w + gap), r.getY(), w, r.getHeight());
            g.setColour (theme::panel2);
            g.fillRoundedRectangle (bar, 2.0f);
            const auto& s = st[(size_t) c];
            auto yFor = [&bar] (float db) { return bar.getBottom() - bar.getHeight() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };

            // peak (gradient) and RMS (solid)
            juce::ColourGradient grad (theme::bad, 0, yFor (0.0f), theme::good, 0, bar.getBottom(), false);
            grad.addColour (0.10, theme::warn);   // -6 dB
            grad.addColour (0.30, theme::good);   // -18 dB
            g.setGradientFill (grad);
            g.setOpacity (0.55f);
            g.fillRect (bar.withTop (yFor (s.peak)));
            g.setOpacity (1.0f);
            g.fillRect (bar.withTop (yFor (s.rms)).reduced (w * 0.2f, 0.0f));
            g.setColour (theme::text);
            g.fillRect (bar.getX(), yFor (s.hold) - 1.0f, bar.getWidth(), 2.0f);
        }
        // scale ticks
        g.setColour (theme::bg.withAlpha (0.6f));
        for (int db : { -6, -12, -18, -24, -36, -48 })
        {
            const float y = r.getBottom() - r.getHeight() * ((float) db + 60.0f) / 60.0f;
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
        }
    }

private:
    struct State { float peak = -100.0f, rms = -100.0f, hold = -100.0f, maxPeak = -100.0f; double holdTime = 0.0; };
    LevelMeter& meter;
    juce::String caption;
    std::array<State, 2> st;
    int numCh = 1;
};

/** Read-outs of the loudness meter with ACX checks. */
class LoudnessPanel : public juce::Component
{
public:
    LoudnessPanel (NarratorSuiteProcessor& p) : proc (p)
    {
        reset.setButtonText ("Reset");
        reset.setTooltip (U ("Vynuluje měření (integrovaná hlasitost, celkové RMS, max. peak, šum)."));
        reset.onClick = [this] { proc.loudness.requestReset(); };
        addAndMakeVisible (reset);
        dualMono.attach (p.apvts, pid::dualMono);
        dualMono.setTooltip (U ("U mono stopy počítá LUFS, jako by šlo o stejný signál ve dvou kanálech (+3 dB). "
                                "Odpovídá to měření mono souboru v mnoha přehrávačích a měřácích."));
        addAndMakeVisible (dualMono);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto bottom = r.removeFromBottom (24);
        reset.setBounds (bottom.removeFromRight (60));
        dualMono.setBounds (bottom.withTrimmedRight (4));
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().withTrimmedBottom (28.0f);
        auto& L = proc.loudness;
        auto fmt = [] (float v, const char* unit) { return v < -150.0f ? juce::String (U ("—")) : juce::String (v, 1) + " " + U (unit); };

        const float rowH = 17.0f;
        auto row = [&] (const juce::String& name, const juce::String& value, juce::Colour c = theme::text)
        {
            auto line = r.removeFromTop (rowH);
            g.setColour (theme::textDim);
            g.setFont (theme::font (12.0f));
            g.drawText (name, line, juce::Justification::centredLeft);
            g.setColour (c);
            g.setFont (theme::font (12.5f, true));
            g.drawText (value, line, juce::Justification::centredRight);
        };

        g.setColour (theme::text);
        g.setFont (theme::font (12.5f, true));
        g.drawText (U ("Hlasitost (výstup)"), r.removeFromTop (18.0f), juce::Justification::centredLeft);
        row ("LUFS M", fmt (L.getMomentary(), "LUFS"));
        row ("LUFS S", fmt (L.getShortTerm(), "LUFS"));
        row (U ("LUFS I"), fmt (L.getIntegrated(), "LUFS"), theme::accent);
        r.removeFromTop (6.0f);

        const float rms = L.getTotalRmsDb(), pk = L.getMaxPeakDb(), nf = L.getNoiseFloorDb();
        const bool hasData = L.getMeasuredSeconds() > 0.5;
        auto check = [hasData] (bool ok) { return ! hasData ? theme::textDim : (ok ? theme::good : theme::bad); };

        g.setColour (theme::text);
        g.setFont (theme::font (12.5f, true));
        g.drawText (U ("Kontrola ACX"), r.removeFromTop (18.0f), juce::Justification::centredLeft);
        row (U ("RMS celkem"), fmt (rms, "dB"), check (rms >= -23.0f && rms <= -18.0f));
        row (U ("Max. peak"), fmt (pk, "dB"), check (pk <= -3.0f));
        row (U ("Šum v pauzách"), fmt (nf, "dB"), check (nf <= -60.0f));
        const double sec = L.getMeasuredSeconds();
        row (U ("Měřeno"), juce::String ((int) sec / 60) + ":" + juce::String ((int) sec % 60).paddedLeft ('0', 2));

        g.setColour (theme::textDim.withAlpha (0.8f));
        g.setFont (theme::font (10.5f));
        g.drawFittedText (U ("ACX: RMS −23 až −18 dB, peak ≤ −3 dB, šum ≤ −60 dB"), r.removeFromTop (28.0f).toNearestInt(), juce::Justification::topLeft, 2);
    }

private:
    NarratorSuiteProcessor& proc;
    juce::TextButton reset;
    Toggle dualMono { U ("Mono = dual") };
};
} // namespace ns
