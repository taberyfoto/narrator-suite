#include "Parameters.h"
#include "dsp/SVF.h"

namespace ns
{
using APF = juce::AudioParameterFloat;
using APB = juce::AudioParameterBool;
using APC = juce::AudioParameterChoice;

namespace
{
juce::NormalisableRange<float> logRange (float lo, float hi)
{
    return juce::NormalisableRange<float> (
        lo, hi,
        [] (float start, float end, float v) { return start * std::pow (end / start, v); },
        [] (float start, float end, float x) { return std::log (x / start) / std::log (end / start); },
        [] (float start, float end, float x) { return juce::jlimit (start, end, x); });
}

juce::String fmtFreq (float hz)
{
    if (hz >= 1000.0f)
        return juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz";
    return juce::String (juce::roundToInt (hz)) + " Hz";
}

float parseFreq (const juce::String& t)
{
    auto s = t.trim().toLowerCase();
    const bool k = s.containsChar ('k');
    float v = s.retainCharacters ("0123456789.,-").replaceCharacter (',', '.').getFloatValue();
    if (k) v *= 1000.0f;
    return v;
}

juce::String fmtDb (float v, int dec = 1)
{
    return (v > 0.0f ? "+" : "") + juce::String (v, dec) + " dB";
}

juce::String fmtMs (float v)
{
    if (v >= 1000.0f) return juce::String (v / 1000.0f, 2) + " s";
    return juce::String (v, v < 10.0f ? 1 : 0) + " ms";
}

float parseNum (const juce::String& t)
{
    return t.retainCharacters ("0123456789.,-").replaceCharacter (',', '.').getFloatValue();
}

auto attrFreq()  { return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return fmtFreq (v); }).withValueFromStringFunction (parseFreq); }
auto attrDb (int dec = 1) { return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([dec] (float v, int) { return fmtDb (v, dec); }).withValueFromStringFunction (parseNum); }
auto attrDbAmount() { return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; }).withValueFromStringFunction (parseNum); }
auto attrMs()    { return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return fmtMs (v); })
                                                                .withValueFromStringFunction ([] (const juce::String& t) { auto v = parseNum (t); return t.containsIgnoreCase ("ms") ? v : (t.trim().endsWithChar ('s') ? v * 1000.0f : v); }); }
auto attrRatio() { return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 10.0f ? 1 : 0) + ":1"; }).withValueFromStringFunction (parseNum); }
auto attrPct()   { return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }).withValueFromStringFunction (parseNum); }
auto attrQ()     { return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 1.0f ? 2 : (v < 10.0f ? 2 : 1)); }).withValueFromStringFunction (parseNum); }
auto attrPlain (int dec = 1) { return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([dec] (float v, int) { return juce::String (v, dec); }).withValueFromStringFunction (parseNum); }

juce::NormalisableRange<float> msRange (float lo, float hi, float centre)
{
    juce::NormalisableRange<float> r (lo, hi);
    r.setSkewForCentre (centre);
    return r;
}
} // namespace

juce::StringArray filterTypeNames()
{
    return { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" };
}

juce::StringArray slopeNames()
{
    juce::StringArray s;
    for (auto v : kCutSlopes)
        s.add (juce::String (v) + U (" dB/okt"));
    return s;
}

float defaultBandFreq (int band)
{
    static const float f[numEQBands] = { 80.0f, 180.0f, 350.0f, 800.0f, 2000.0f, 3500.0f, 7000.0f, 12000.0f };
    return f[juce::jlimit (0, numEQBands - 1, band)];
}

int defaultBandType (int band)
{
    if (band == 0) return (int) FilterType::LowCut;
    if (band == numEQBands - 1) return (int) FilterType::HighShelf;
    return (int) FilterType::Bell;
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto id = [] (const juce::String& s) { return juce::ParameterID (s, 1); };

    // ---- global
    layout.add (std::make_unique<APF> (id (pid::inGain),  U ("Vstupní zisk"),  juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, attrDb()));
    layout.add (std::make_unique<APF> (id (pid::outGain), U ("Výstupní zisk"), juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, attrDb()));
    layout.add (std::make_unique<APB> (id (pid::dualMono), U ("Mono jako dual-mono"), false));

    // ---- expander
    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("gate", U ("Pauzy (expander)"), " | ");
        g->addChild (std::make_unique<APB> (id (pid::gOn), U ("Pauzy zapnuto"), false));
        g->addChild (std::make_unique<APF> (id (pid::gThr), U ("Pauzy práh"), juce::NormalisableRange<float> (-90.0f, -20.0f, 0.1f), -50.0f, attrDb()));
        g->addChild (std::make_unique<APF> (id (pid::gRange), U ("Pauzy útlum"), juce::NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -10.0f, attrDb()));
        g->addChild (std::make_unique<APF> (id (pid::gRatio), U ("Pauzy poměr"), msRange (1.0f, 10.0f, 2.5f), 2.0f, attrRatio()));
        g->addChild (std::make_unique<APF> (id (pid::gAtt), U ("Pauzy náběh"), msRange (0.1f, 50.0f, 5.0f), 2.0f, attrMs()));
        g->addChild (std::make_unique<APF> (id (pid::gHold), U ("Pauzy držení"), msRange (0.0f, 1000.0f, 150.0f), 120.0f, attrMs()));
        g->addChild (std::make_unique<APF> (id (pid::gRel), U ("Pauzy doběh"), msRange (10.0f, 2000.0f, 250.0f), 250.0f, attrMs()));
        layout.add (std::move (g));
    }

    // ---- equalizer
    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("eq", "EQ", " | ");
        g->addChild (std::make_unique<APB> (id (pid::eqOn), U ("EQ zapnuto"), true));
        for (int b = 0; b < numEQBands; ++b)
        {
            const auto n = "EQ " + juce::String (b + 1) + " ";
            auto bg = std::make_unique<juce::AudioProcessorParameterGroup> ("eqb" + juce::String (b + 1), U ("Pásmo ") + juce::String (b + 1), " | ");
            bg->addChild (std::make_unique<APB> (id (pid::eq (b, "On")), n + U ("zapnuto"), false));
            bg->addChild (std::make_unique<APC> (id (pid::eq (b, "Type")), n + U ("typ"), filterTypeNames(), defaultBandType (b)));
            bg->addChild (std::make_unique<APF> (id (pid::eq (b, "Freq")), n + U ("frekvence"), logRange (20.0f, 20000.0f), defaultBandFreq (b), attrFreq()));
            bg->addChild (std::make_unique<APF> (id (pid::eq (b, "Gain")), n + U ("zisk"), juce::NormalisableRange<float> (-30.0f, 30.0f, 0.01f), 0.0f, attrDb()));
            bg->addChild (std::make_unique<APF> (id (pid::eq (b, "Q")), n + "Q", logRange (0.1f, 30.0f), 0.7071f, attrQ()));
            bg->addChild (std::make_unique<APC> (id (pid::eq (b, "Slope")), n + U ("strmost"), slopeNames(), 3));
            bg->addChild (std::make_unique<APB> (id (pid::eq (b, "Dyn")), n + U ("dynamika"), false));
            bg->addChild (std::make_unique<APF> (id (pid::eq (b, "Thr")), n + U ("práh"), juce::NormalisableRange<float> (-80.0f, 0.0f, 0.1f), -30.0f, attrDb()));
            bg->addChild (std::make_unique<APF> (id (pid::eq (b, "Range")), n + U ("rozsah dynamiky"), juce::NormalisableRange<float> (-30.0f, 30.0f, 0.1f), -6.0f, attrDb()));
            bg->addChild (std::make_unique<APF> (id (pid::eq (b, "Ratio")), n + U ("poměr"), msRange (1.1f, 20.0f, 3.0f), 3.0f, attrRatio()));
            bg->addChild (std::make_unique<APF> (id (pid::eq (b, "Att")), n + U ("náběh"), msRange (0.1f, 200.0f, 10.0f), 5.0f, attrMs()));
            bg->addChild (std::make_unique<APF> (id (pid::eq (b, "Rel")), n + U ("doběh"), msRange (5.0f, 2000.0f, 150.0f), 80.0f, attrMs()));
            g->addChild (std::move (bg));
        }
        layout.add (std::move (g));
    }

    // ---- resonance suppressor
    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("res", "Rezonance", " | ");
        g->addChild (std::make_unique<APB> (id (pid::rOn), U ("Rezonance zapnuto"), false));
        g->addChild (std::make_unique<APF> (id (pid::rDepth), U ("Rezonance hloubka"), juce::NormalisableRange<float> (0.0f, 20.0f, 0.1f), 6.0f, attrDbAmount()));
        g->addChild (std::make_unique<APF> (id (pid::rSens), U ("Rezonance citlivost"), juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f), 5.0f, attrPlain (1)));
        g->addChild (std::make_unique<APF> (id (pid::rSharp), U ("Rezonance ostrost"), juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f), 5.0f, attrPlain (1)));
        g->addChild (std::make_unique<APF> (id (pid::rAtt), U ("Rezonance náběh"), msRange (0.5f, 100.0f, 10.0f), 5.0f, attrMs()));
        g->addChild (std::make_unique<APF> (id (pid::rRel), U ("Rezonance doběh"), msRange (5.0f, 1000.0f, 100.0f), 60.0f, attrMs()));
        g->addChild (std::make_unique<APF> (id (pid::rLow), U ("Rezonance od"), logRange (20.0f, 20000.0f), 400.0f, attrFreq()));
        g->addChild (std::make_unique<APF> (id (pid::rHigh), U ("Rezonance do"), logRange (20.0f, 20000.0f), 12000.0f, attrFreq()));
        g->addChild (std::make_unique<APF> (id (pid::rMix), U ("Rezonance mix"), juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, attrPct()));
        g->addChild (std::make_unique<APB> (id (pid::rDelta), U ("Rezonance poslech rozdílu"), false));
        g->addChild (std::make_unique<APC> (id (pid::rQuality), U ("Rezonance rozlišení"),
                                            juce::StringArray { U ("Nízká latence"), U ("Standard"), U ("Vysoké rozlišení") }, 1));
        layout.add (std::move (g));
    }

    // ---- compressor
    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("comp", "Komprese", " | ");
        g->addChild (std::make_unique<APB> (id (pid::cOn), U ("Komprese zapnuto"), false));
        g->addChild (std::make_unique<APF> (id (pid::cThr), U ("Komprese práh"), juce::NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -20.0f, attrDb()));
        g->addChild (std::make_unique<APF> (id (pid::cRatio), U ("Komprese poměr"), msRange (1.0f, 20.0f, 3.0f), 3.0f, attrRatio()));
        g->addChild (std::make_unique<APF> (id (pid::cAtt), U ("Komprese náběh"), msRange (0.1f, 100.0f, 10.0f), 10.0f, attrMs()));
        g->addChild (std::make_unique<APF> (id (pid::cRel), U ("Komprese doběh"), msRange (10.0f, 2000.0f, 150.0f), 120.0f, attrMs()));
        g->addChild (std::make_unique<APF> (id (pid::cKnee), U ("Komprese koleno"), juce::NormalisableRange<float> (0.0f, 18.0f, 0.1f), 6.0f, attrDbAmount()));
        g->addChild (std::make_unique<APF> (id (pid::cMakeup), U ("Komprese dorovnání"), juce::NormalisableRange<float> (-12.0f, 24.0f, 0.1f), 0.0f, attrDb()));
        g->addChild (std::make_unique<APF> (id (pid::cMix), U ("Komprese mix"), juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, attrPct()));
        layout.add (std::move (g));
    }

    // ---- de-esser
    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("deess", "De-esser", " | ");
        g->addChild (std::make_unique<APB> (id (pid::dOn), U ("De-esser zapnuto"), false));
        g->addChild (std::make_unique<APF> (id (pid::dFreq), U ("De-esser frekvence"), logRange (2000.0f, 14000.0f), 6000.0f, attrFreq()));
        g->addChild (std::make_unique<APF> (id (pid::dThr), U ("De-esser práh"), juce::NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -30.0f, attrDb()));
        g->addChild (std::make_unique<APF> (id (pid::dRange), U ("De-esser max. útlum"), juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f), 8.0f, attrDbAmount()));
        g->addChild (std::make_unique<APC> (id (pid::dMode), U ("De-esser režim"), juce::StringArray { U ("Jen výšky"), U ("Celé pásmo") }, 0));
        g->addChild (std::make_unique<APB> (id (pid::dListen), U ("De-esser poslech"), false));
        layout.add (std::move (g));
    }

    // ---- limiter
    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("lim", "Limiter", " | ");
        g->addChild (std::make_unique<APB> (id (pid::lOn), U ("Limiter zapnuto"), false));
        g->addChild (std::make_unique<APF> (id (pid::lCeil), U ("Limiter strop"), juce::NormalisableRange<float> (-12.0f, 0.0f, 0.1f), -3.0f, attrDb()));
        g->addChild (std::make_unique<APF> (id (pid::lRel), U ("Limiter doběh"), msRange (5.0f, 1000.0f, 80.0f), 80.0f, attrMs()));
        layout.add (std::move (g));
    }

    return layout;
}
} // namespace ns
