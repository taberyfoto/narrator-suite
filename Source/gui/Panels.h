#pragma once

#include "../PluginProcessor.h"
#include "Controls.h"

namespace ns
{
/** Base class: title + one-line description, knobs laid out in a row. */
class ModulePanel : public juce::Component
{
public:
    ModulePanel (juce::String t, juce::String d, juce::Colour c) : title (std::move (t)), description (std::move (d)), colour (c) {}

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (theme::panel);
        g.fillRoundedRectangle (r, 6.0f);
        auto head = r.reduced (14.0f, 8.0f).removeFromTop (20.0f);
        g.setColour (colour);
        g.setFont (theme::font (15.0f, true));
        g.drawText (title, head, juce::Justification::centredLeft);
        const float tw = (float) juce::GlyphArrangement::getStringWidthInt (theme::font (15.0f, true), title);
        g.setColour (theme::textDim);
        g.setFont (theme::font (12.0f));
        g.drawText (description, head.withTrimmedLeft (tw + 14.0f), juce::Justification::centredLeft);
    }

    virtual void setGainReduction (float) {}

protected:
    juce::Rectangle<int> contentArea() const { return getLocalBounds().reduced (14, 8).withTrimmedTop (28); }

    void layoutKnobRow (juce::Rectangle<int> area, std::initializer_list<juce::Component*> items, int knobW = 86)
    {
        for (auto* c : items)
            c->setBounds (area.removeFromLeft (knobW).withHeight (juce::jmin (area.getHeight(), 104)));
    }

    juce::String title, description;
    juce::Colour colour;
};

//==============================================================================
class GatePanel : public ModulePanel
{
public:
    GatePanel (juce::AudioProcessorValueTreeState& s)
        : ModulePanel (U ("Pauzy"), U ("Expander ztiší dýchání a ruch mezi frázemi. Hlas nechá být."), theme::good)
    {
        for (auto* k : { &thr, &range, &ratio, &att, &hold, &rel }) { addAndMakeVisible (k); k->setColour (colour); }
        thr.attach (s, pid::gThr);   thr.setHelp (U ("Pod touto úrovní se signál začne ztišovat. Nastav těsně nad úroveň ruchu v pauzách."));
        range.attach (s, pid::gRange); range.setHelp (U ("O kolik nejvýš se pauzy ztiší. −6 až −12 dB zní přirozeně, víc už může působit „mrtvě“."));
        ratio.attach (s, pid::gRatio); ratio.setHelp (U ("Jak rychle s klesající úrovní roste útlum."));
        att.attach (s, pid::gAtt);   att.setHelp (U ("Jak rychle se expander otevře, když začneš mluvit."));
        hold.attach (s, pid::gHold); hold.setHelp (U ("Jak dlouho zůstane otevřený po konci slova - chrání doznívání konců slov."));
        rel.attach (s, pid::gRel);   rel.setHelp (U ("Jak plynule se pauza ztiší."));
        addAndMakeVisible (gr);
    }
    void resized() override
    {
        auto r = contentArea();
        auto grArea = r.removeFromRight (200);
        layoutKnobRow (r, { &thr, &range, &ratio, &att, &hold, &rel });
        gr.setBounds (grArea.withSizeKeepingCentre (190, 18).withY (grArea.getY() + 40));
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        g.setColour (theme::textDim); g.setFont (theme::font (11.5f));
        g.drawText (U ("Útlum"), gr.getBounds().translated (0, -18), juce::Justification::centredLeft);
    }
    void setGainReduction (float db) override { gr.setValue (db); }

private:
    Knob thr { U ("Práh") }, range { U ("Max. útlum") }, ratio { U ("Poměr") }, att { U ("Náběh") }, hold { U ("Držení") }, rel { U ("Doběh") };
    GRBar gr;
};

//==============================================================================
class EQPanel : public ModulePanel, private juce::Timer
{
public:
    EQPanel (NarratorSuiteProcessor& p)
        : ModulePanel ("EQ", U ("Klikni na bod v grafu, táhni myší. Dvojklik = nové pásmo, kolečko = Q, Alt + tah = poslech."), theme::accent),
          proc (p), apvts (p.apvts)
    {
        for (int b = 0; b < numEQBands; ++b)
        {
            auto* btn = bandButtons.add (new juce::TextButton (juce::String (b + 1)));
            btn->setClickingTogglesState (false);
            btn->onClick = [this, b] { setBand (b); if (onBandChosen) onBandChosen (b); };
            addAndMakeVisible (btn);
        }
        addAndMakeVisible (on);
        addAndMakeVisible (dyn);
        addAndMakeVisible (type);
        addAndMakeVisible (slope);
        for (auto* k : { &freq, &gain, &q, &thr, &range, &ratio, &att, &rel })
            addAndMakeVisible (k);

        listen.setClickingTogglesState (true);
        listen.setTooltip (U ("Pustí jen oblast tohoto pásma - pomůže najít problémovou frekvenci."));
        listen.onClick = [this] { proc.eqListenBand.store (listen.getToggleState() ? band : -1); };
        addAndMakeVisible (listen);

        eqOn.attach (apvts, pid::eqOn);
        type.setTooltip (U ("Typ filtru: Bell = zvon, Shelf = police, Cut = ořez, Notch = úzký zářez."));
        freq.setHelp (U ("Frekvence pásma."));
        gain.setHelp (U ("Zesílení / zeslabení pásma."));
        q.setHelp (U ("Šířka pásma: větší Q = užší. U ořezů určuje rezonanci na hraně."));
        dyn.setTooltip (U ("Dynamické pásmo: zisk se mění podle síly signálu v pásmu (jako u Pro-Q)."));
        thr.setHelp (U ("Úroveň signálu v pásmu, od které začne dynamika pracovat."));
        range.setHelp (U ("Kam až se může zisk pásma dynamicky posunout. Záporné = ztlumí, když je pásmo moc silné."));
        ratio.setHelp (U ("Jak silně dynamika reaguje na překročení prahu."));
        att.setHelp (U ("Rychlost reakce dynamiky."));
        rel.setHelp (U ("Rychlost návratu dynamiky."));
        setBand (0);
        startTimerHz (10);
    }

    ~EQPanel() override { proc.eqListenBand.store (-1); }

    std::function<void (int)> onBandChosen;

    void setBand (int b)
    {
        band = juce::jlimit (0, numEQBands - 1, b);
        const auto c = theme::bandColour (band);
        on.attach (apvts, pid::eq (band, "On"));
        on.setColour (juce::ToggleButton::tickColourId, c);
        on.setButtonText (U ("Pásmo ") + juce::String (band + 1));
        dyn.attach (apvts, pid::eq (band, "Dyn"));
        dyn.setColour (juce::ToggleButton::tickColourId, c);
        type.attach (apvts, pid::eq (band, "Type"));
        slope.attach (apvts, pid::eq (band, "Slope"));
        freq.attach (apvts, pid::eq (band, "Freq"));
        gain.attach (apvts, pid::eq (band, "Gain"));
        q.attach (apvts, pid::eq (band, "Q"));
        thr.attach (apvts, pid::eq (band, "Thr"));
        range.attach (apvts, pid::eq (band, "Range"));
        ratio.attach (apvts, pid::eq (band, "Ratio"));
        att.attach (apvts, pid::eq (band, "Att"));
        rel.attach (apvts, pid::eq (band, "Rel"));
        for (auto* k : { &freq, &gain, &q, &thr, &range, &ratio, &att, &rel })
            k->setColour (c);
        if (listen.getToggleState())
            proc.eqListenBand.store (band);
        for (int i = 0; i < bandButtons.size(); ++i)
            bandButtons[i]->setToggleState (i == band, juce::dontSendNotification);
        updateVisibility();
        repaint();
    }

    void resized() override
    {
        auto r = contentArea();
        // module power at top right
        eqOn.setBounds (getLocalBounds().reduced (14, 8).removeFromTop (20).removeFromRight (110));

        auto left = r.removeFromLeft (300);
        auto btnRow = left.removeFromTop (28);
        const int bw = (btnRow.getWidth() - 7 * 4) / 8;
        for (int i = 0; i < bandButtons.size(); ++i)
            bandButtons[i]->setBounds (btnRow.removeFromLeft (bw).withTrimmedRight (0)), btnRow.removeFromLeft (4);
        left.removeFromTop (10);
        auto row1 = left.removeFromTop (24);
        on.setBounds (row1.removeFromLeft (120));
        listen.setBounds (row1.removeFromRight (90));
        left.removeFromTop (8);
        auto row2 = left.removeFromTop (26);
        type.setBounds (row2.removeFromLeft (140));
        row2.removeFromLeft (8);
        slope.setBounds (row2.removeFromLeft (130));
        left.removeFromTop (8);
        dyn.setBounds (left.removeFromTop (24).removeFromLeft (220));

        r.removeFromLeft (16);
        layoutKnobRow (r.removeFromLeft (86 * 3), { &freq, &gain, &q });
        dynArea = r.withTrimmedLeft (10);
        layoutKnobRow (r.withTrimmedLeft (20), { &thr, &range, &ratio, &att, &rel });
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        g.setColour (theme::outline);
        g.drawVerticalLine (dynArea.getX(), (float) dynArea.getY() + 4.0f, (float) dynArea.getY() + 96.0f);
        if (! dynActive)
        {
            g.setColour (theme::textDim.withAlpha (0.8f));
            g.setFont (theme::font (11.5f));
            g.drawText (U ("Dynamika vypnutá"), dynArea.withTrimmedLeft (20).withHeight (14).translated (0, 104), juce::Justification::centredLeft);
        }
    }

private:
    void timerCallback() override { updateVisibility(); }

    void updateVisibility()
    {
        const auto t = (FilterType) (int) apvts.getRawParameterValue (pid::eq (band, "Type"))->load();
        slope.setVisible (typeIsCut (t));
        gain.setEnabled (typeHasGain (t));
        dyn.setEnabled (typeHasGain (t));
        const bool d = typeHasGain (t) && apvts.getRawParameterValue (pid::eq (band, "Dyn"))->load() > 0.5f;
        if (d != dynActive) { dynActive = d; repaint(); }
        for (auto* k : { &thr, &range, &ratio, &att, &rel })
            k->setEnabled (d);
        for (int i = 0; i < bandButtons.size(); ++i)
        {
            const bool bon = apvts.getRawParameterValue (pid::eq (i, "On"))->load() > 0.5f;
            bandButtons[i]->setColour (juce::TextButton::buttonColourId, bon ? theme::bandColour (i).withAlpha (0.35f) : theme::panel2);
            bandButtons[i]->setColour (juce::TextButton::buttonOnColourId, theme::bandColour (i).withAlpha (bon ? 0.75f : 0.3f));
        }
    }

    NarratorSuiteProcessor& proc;
    juce::AudioProcessorValueTreeState& apvts;
    int band = 0;
    bool dynActive = false;
    juce::Rectangle<int> dynArea;
    juce::OwnedArray<juce::TextButton> bandButtons;
    Toggle on { U ("Pásmo 1") }, dyn { U ("Dynamické pásmo") }, eqOn { U ("EQ zapnut") };
    Choice type, slope;
    juce::TextButton listen { U ("Poslech") };
    Knob freq { U ("Frekvence") }, gain { U ("Zisk") }, q { "Q" },
         thr { U ("Práh") }, range { U ("Rozsah") }, ratio { U ("Poměr") }, att { U ("Náběh") }, rel { U ("Doběh") };
};

//==============================================================================
class ResonancePanel : public ModulePanel, private juce::Timer
{
public:
    ResonancePanel (NarratorSuiteProcessor& p)
        : ModulePanel ("Rezonance", U ("Dynamicky tlumí rezonance a ostré tóny (místnost, mikrofon, nosovost)."), theme::resonance), proc (p)
    {
        auto& s = p.apvts;
        for (auto* k : { &depth, &sens, &sharp, &att, &rel, &low, &high, &mix }) { addAndMakeVisible (k); k->setColour (colour); }
        depth.attach (s, pid::rDepth); depth.setHelp (U ("Maximální ztlumení rezonance. 3–6 dB bývá pro hlas tak akorát."));
        sens.attach (s, pid::rSens);   sens.setHelp (U ("Citlivost: čím víc, tím menší výčnělky ve spektru začne tlumit."));
        sharp.attach (s, pid::rSharp); sharp.setHelp (U ("Ostrost: čím víc, tím užší oblasti zpracovává (přesnější, ale může znít „fázově“)."));
        att.attach (s, pid::rAtt);     att.setHelp (U ("Jak rychle tlumení nastoupí."));
        rel.attach (s, pid::rRel);     rel.setHelp (U ("Jak rychle se tlumení uvolní."));
        low.attach (s, pid::rLow);     low.setHelp (U ("Spodní hranice zpracovávané oblasti."));
        high.attach (s, pid::rHigh);   high.setHelp (U ("Horní hranice zpracovávané oblasti."));
        mix.attach (s, pid::rMix);     mix.setHelp (U ("Poměr zpracovaného a původního signálu."));
        delta.attach (s, pid::rDelta); delta.setTooltip (U ("Pustí jen to, co modul odebírá. Mělo by to znít jako tenké „pískání“, ne jako hlas."));
        quality.attach (s, pid::rQuality);
        quality.setTooltip (U ("Rozlišení analýzy. Nízká latence = vhodné při nahrávání s odposlechem přes plugin."));
        addAndMakeVisible (delta);
        addAndMakeVisible (quality);
        addAndMakeVisible (onBtn);
        onBtn.attach (s, pid::rOn);
        startTimerHz (4);
    }
    void resized() override
    {
        onBtn.setBounds (getLocalBounds().reduced (14, 8).removeFromTop (20).removeFromRight (130));
        auto r = contentArea();
        auto right = r.removeFromRight (190);
        layoutKnobRow (r, { &depth, &sens, &sharp, &att, &rel, &low, &high, &mix });
        quality.setBounds (right.removeFromTop (26).withTrimmedTop (2));
        right.removeFromTop (8);
        delta.setBounds (right.removeFromTop (24));
        latencyArea = right.removeFromTop (40);
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        g.setColour (theme::textDim);
        g.setFont (theme::font (11.5f));
        const double fs = proc.currentSampleRate.load();
        const int lat = proc.res.getLatencySamples();
        g.drawFittedText (U ("Latence modulu: ") + juce::String (1000.0 * lat / fs, 1) + " ms", latencyArea, juce::Justification::topLeft, 2);
    }

private:
    void timerCallback() override { repaint (latencyArea); }
    NarratorSuiteProcessor& proc;
    Knob depth { U ("Hloubka") }, sens { U ("Citlivost") }, sharp { U ("Ostrost") }, att { U ("Náběh") }, rel { U ("Doběh") },
         low { U ("Od") }, high { U ("Do") }, mix { "Mix" };
    Toggle delta { U ("Poslech rozdílu"), theme::resonance }, onBtn { U ("Modul zapnut"), theme::resonance };
    Choice quality;
    juce::Rectangle<int> latencyArea;
};

//==============================================================================
class CompressorPanel : public ModulePanel
{
public:
    CompressorPanel (juce::AudioProcessorValueTreeState& s)
        : ModulePanel ("Komprese", U ("Vyrovná hlasitost hlasu. Pro audioknihy obvykle 2:1 až 3:1 s měkkým kolenem."), theme::warn)
    {
        for (auto* k : { &thr, &ratio, &att, &rel, &knee, &makeup, &mix }) { addAndMakeVisible (k); k->setColour (colour); }
        thr.attach (s, pid::cThr);       thr.setHelp (U ("Úroveň, nad kterou kompresor začne pracovat."));
        ratio.attach (s, pid::cRatio);   ratio.setHelp (U ("Síla komprese."));
        att.attach (s, pid::cAtt);       att.setHelp (U ("Rychlost nástupu. Příliš krátký náběh zabíjí přirozenost řeči."));
        rel.attach (s, pid::cRel);       rel.setHelp (U ("Rychlost uvolnění."));
        knee.attach (s, pid::cKnee);     knee.setHelp (U ("Měkkost přechodu kolem prahu."));
        makeup.attach (s, pid::cMakeup); makeup.setHelp (U ("Dorovnání hlasitosti po kompresi."));
        mix.attach (s, pid::cMix);       mix.setHelp (U ("Paralelní komprese: poměr komprimovaného a původního signálu."));
        addAndMakeVisible (gr);
    }
    void resized() override
    {
        auto r = contentArea();
        auto grArea = r.removeFromRight (200);
        layoutKnobRow (r, { &thr, &ratio, &att, &rel, &knee, &makeup, &mix });
        gr.setBounds (grArea.withSizeKeepingCentre (190, 18).withY (grArea.getY() + 40));
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        g.setColour (theme::textDim); g.setFont (theme::font (11.5f));
        g.drawText (U ("Komprese (gain reduction)"), gr.getBounds().translated (0, -18), juce::Justification::centredLeft);
    }
    void setGainReduction (float db) override { gr.setValue (db); }

private:
    Knob thr { U ("Práh") }, ratio { U ("Poměr") }, att { U ("Náběh") }, rel { U ("Doběh") }, knee { U ("Koleno") }, makeup { U ("Dorovnání") }, mix { "Mix" };
    GRBar gr;
};

//==============================================================================
class DeEsserPanel : public ModulePanel
{
public:
    DeEsserPanel (juce::AudioProcessorValueTreeState& s)
        : ModulePanel ("De-esser", U ("Ztlumí ostré sykavky (s, š, c, č, z, ž)."), juce::Colour (0xffb197fc))
    {
        for (auto* k : { &freq, &thr, &range }) { addAndMakeVisible (k); k->setColour (colour); }
        freq.attach (s, pid::dFreq);   freq.setHelp (U ("Od jaké frekvence se sykavky hledají a tlumí. Muži obvykle 5–7 kHz, ženy 6–9 kHz."));
        thr.attach (s, pid::dThr);     thr.setHelp (U ("Citlivost: nižší práh = zasahuje častěji."));
        range.attach (s, pid::dRange); range.setHelp (U ("Maximální ztlumení sykavky."));
        mode.attach (s, pid::dMode);   mode.setTooltip (U ("Jen výšky = tlumí jen oblast sykavek (přirozenější). Celé pásmo = ztiší celý signál."));
        listen.attach (s, pid::dListen); listen.setTooltip (U ("Pustí jen detekční signál - snáz najdeš frekvenci sykavek."));
        addAndMakeVisible (mode);
        addAndMakeVisible (listen);
        addAndMakeVisible (gr);
    }
    void resized() override
    {
        auto r = contentArea();
        auto grArea = r.removeFromRight (200);
        layoutKnobRow (r.removeFromLeft (86 * 3), { &freq, &thr, &range });
        r.removeFromLeft (20);
        mode.setBounds (r.removeFromTop (26).removeFromLeft (150).withY (r.getY() + 20));
        listen.setBounds (juce::Rectangle<int> (mode.getX(), mode.getBottom() + 12, 180, 24));
        gr.setBounds (grArea.withSizeKeepingCentre (190, 18).withY (grArea.getY() + 40));
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        g.setColour (theme::textDim); g.setFont (theme::font (11.5f));
        g.drawText (U ("Ztlumení sykavek"), gr.getBounds().translated (0, -18), juce::Justification::centredLeft);
        g.drawText (U ("Režim"), mode.getBounds().translated (0, -18), juce::Justification::centredLeft);
    }
    void setGainReduction (float db) override { gr.setValue (db); }

private:
    Knob freq { U ("Frekvence") }, thr { U ("Práh") }, range { U ("Max. útlum") };
    Choice mode;
    Toggle listen { U ("Poslech sykavek"), juce::Colour (0xffb197fc) };
    GRBar gr;
};

//==============================================================================
class LimiterPanel : public ModulePanel
{
public:
    LimiterPanel (juce::AudioProcessorValueTreeState& s)
        : ModulePanel ("Limiter", U ("Pojistka špiček: výstup nikdy nepřekročí strop (ACX: −3 dB)."), theme::bad)
    {
        for (auto* k : { &ceil, &rel }) { addAndMakeVisible (k); k->setColour (colour); }
        ceil.attach (s, pid::lCeil); ceil.setHelp (U ("Nejvyšší povolená úroveň špiček na výstupu."));
        rel.attach (s, pid::lRel);   rel.setHelp (U ("Jak rychle se limiter uvolní."));
        addAndMakeVisible (gr);
    }
    void resized() override
    {
        auto r = contentArea();
        auto grArea = r.removeFromRight (200);
        layoutKnobRow (r, { &ceil, &rel });
        infoArea = r.withTrimmedLeft (86 * 2 + 24).withTrimmedRight (20).withHeight (60).translated (0, 20);
        gr.setBounds (grArea.withSizeKeepingCentre (190, 18).withY (grArea.getY() + 40));
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        g.setColour (theme::textDim); g.setFont (theme::font (11.5f));
        g.drawText (U ("Limitace"), gr.getBounds().translated (0, -18), juce::Justification::centredLeft);
        g.drawFittedText (U ("Lookahead 1,5 ms (latence). Limiter by měl zasahovat jen výjimečně - "
                             "pokud ukazuje víc než 2–3 dB, uber vstup nebo dorovnání kompresoru."), infoArea, juce::Justification::topLeft, 3);
    }
    void setGainReduction (float db) override { gr.setValue (db); }

private:
    Knob ceil { U ("Strop") }, rel { U ("Doběh") };
    GRBar gr;
    juce::Rectangle<int> infoArea;
};

//==============================================================================
/** Small card in the signal chain strip. */
class ModuleCard : public juce::Component
{
public:
    ModuleCard (juce::String n, juce::Colour c) : name (std::move (n)), colour (c), power ("", c)
    {
        addAndMakeVisible (power);
        power.setTooltip (U ("Zapnout / vypnout modul"));
        gr.showText = false;
        addAndMakeVisible (gr);
        gr.setInterceptsMouseClicks (false, false);
    }

    void attachPower (juce::AudioProcessorValueTreeState& s, const juce::String& id) { power.attach (s, id); }
    void setSelected (bool b) { selected = b; repaint(); }
    void setGainReduction (float db, float maxDb = 12.0f) { gr.maxDb = maxDb; gr.setValue (db); lastGr = db; }
    std::function<void()> onClick;

    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        power.setBounds (r.removeFromLeft (22).withSizeKeepingCentre (22, 22).withY (r.getY()));
        gr.setBounds (getLocalBounds().reduced (10, 0).removeFromBottom (12).withTrimmedBottom (6));
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (selected ? theme::panel2.brighter (0.06f) : theme::panel);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (selected ? colour : theme::outline);
        g.drawRoundedRectangle (r, 6.0f, selected ? 1.6f : 1.0f);
        g.setColour (power.getToggleState() ? theme::text : theme::textDim);
        g.setFont (theme::font (13.5f, true));
        g.drawText (name, r.reduced (36.0f, 6.0f).withHeight (22.0f), juce::Justification::centredLeft);
        if (lastGr < -0.1f)
        {
            g.setColour (theme::warn);
            g.setFont (theme::font (11.0f));
            g.drawText (juce::String (lastGr, 1) + " dB", r.reduced (8.0f, 6.0f).withHeight (22.0f), juce::Justification::centredRight);
        }
    }

private:
    juce::String name;
    juce::Colour colour;
    Toggle power;
    GRBar gr;
    bool selected = false;
    float lastGr = 0.0f;
};
} // namespace ns
