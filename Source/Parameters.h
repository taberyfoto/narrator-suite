#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace ns
{
/** UTF-8 string literal helper (all source files are UTF-8). */
inline juce::String U (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

namespace pid
{
    // global
    inline const juce::String inGain   = "inGain";
    inline const juce::String outGain  = "outGain";
    inline const juce::String dualMono = "dualMono";

    // expander ("Pauzy")
    inline const juce::String gOn = "gOn", gThr = "gThr", gRange = "gRange", gRatio = "gRatio",
                              gAtt = "gAtt", gHold = "gHold", gRel = "gRel";

    // equalizer
    inline const juce::String eqOn = "eqOn";
    inline juce::String eq (int band, const char* what) { return "eq" + juce::String (band + 1) + what; }
    // per band suffixes: On Type Freq Gain Q Slope Dyn Thr Range Ratio Att Rel

    // resonance suppressor
    inline const juce::String rOn = "rOn", rDepth = "rDepth", rSens = "rSens", rSharp = "rSharp",
                              rAtt = "rAtt", rRel = "rRel", rLow = "rLow", rHigh = "rHigh",
                              rMix = "rMix", rDelta = "rDelta", rQuality = "rQuality";

    // compressor
    inline const juce::String cOn = "cOn", cThr = "cThr", cRatio = "cRatio", cAtt = "cAtt",
                              cRel = "cRel", cKnee = "cKnee", cMakeup = "cMakeup", cMix = "cMix";

    // de-esser
    inline const juce::String dOn = "dOn", dFreq = "dFreq", dThr = "dThr", dRange = "dRange",
                              dMode = "dMode", dListen = "dListen";

    // limiter
    inline const juce::String lOn = "lOn", lCeil = "lCeil", lRel = "lRel";
}

constexpr int numEQBands = 8;

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

juce::StringArray filterTypeNames();
juce::StringArray slopeNames();

/** Default frequency / type of each EQ band. */
float defaultBandFreq (int band);
int defaultBandType (int band);
} // namespace ns
