#include "Presets.h"
#include "Parameters.h"

namespace ns
{
const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = []
    {
        std::vector<FactoryPreset> p;

        p.push_back ({ U ("Výchozí (vše vypnuto)"), {} });

        p.push_back ({ U ("Mužský hlas – základ"), {
            { pid::gOn, 1 }, { pid::gThr, -55 }, { pid::gRange, -8 }, { pid::gRatio, 2 }, { pid::gHold, 150 }, { pid::gRel, 300 },
            { pid::eq (0, "On"), 1 }, { pid::eq (0, "Type"), 3 }, { pid::eq (0, "Freq"), 70 }, { pid::eq (0, "Slope"), 3 },
            { pid::eq (1, "On"), 1 }, { pid::eq (1, "Freq"), 220 }, { pid::eq (1, "Gain"), -1.5f }, { pid::eq (1, "Q"), 1.0f },
            { pid::eq (1, "Dyn"), 1 }, { pid::eq (1, "Thr"), -32 }, { pid::eq (1, "Range"), -4 }, { pid::eq (1, "Att"), 10 }, { pid::eq (1, "Rel"), 150 },
            { pid::eq (5, "On"), 1 }, { pid::eq (5, "Freq"), 4000 }, { pid::eq (5, "Gain"), 1.5f }, { pid::eq (5, "Q"), 0.8f },
            { pid::eq (7, "On"), 1 }, { pid::eq (7, "Freq"), 11000 }, { pid::eq (7, "Gain"), 1.5f },
            { pid::rOn, 1 }, { pid::rDepth, 5 }, { pid::rSens, 5 }, { pid::rSharp, 5 }, { pid::rLow, 500 }, { pid::rHigh, 10000 },
            { pid::cOn, 1 }, { pid::cThr, -24 }, { pid::cRatio, 2.5f }, { pid::cAtt, 15 }, { pid::cRel, 150 }, { pid::cKnee, 8 }, { pid::cMakeup, 3 },
            { pid::dOn, 1 }, { pid::dFreq, 6500 }, { pid::dThr, -32 }, { pid::dRange, 6 },
            { pid::lOn, 1 }, { pid::lCeil, -3 } } });

        p.push_back ({ U ("Ženský hlas – základ"), {
            { pid::gOn, 1 }, { pid::gThr, -55 }, { pid::gRange, -8 }, { pid::gRatio, 2 }, { pid::gHold, 150 }, { pid::gRel, 300 },
            { pid::eq (0, "On"), 1 }, { pid::eq (0, "Type"), 3 }, { pid::eq (0, "Freq"), 90 }, { pid::eq (0, "Slope"), 3 },
            { pid::eq (1, "On"), 1 }, { pid::eq (1, "Freq"), 280 }, { pid::eq (1, "Gain"), -1.5f }, { pid::eq (1, "Q"), 1.0f },
            { pid::eq (1, "Dyn"), 1 }, { pid::eq (1, "Thr"), -32 }, { pid::eq (1, "Range"), -4 }, { pid::eq (1, "Att"), 10 }, { pid::eq (1, "Rel"), 150 },
            { pid::eq (5, "On"), 1 }, { pid::eq (5, "Freq"), 4500 }, { pid::eq (5, "Gain"), 1.0f }, { pid::eq (5, "Q"), 0.8f },
            { pid::eq (7, "On"), 1 }, { pid::eq (7, "Freq"), 12000 }, { pid::eq (7, "Gain"), 2.0f },
            { pid::rOn, 1 }, { pid::rDepth, 5 }, { pid::rSens, 5 }, { pid::rSharp, 5 }, { pid::rLow, 600 }, { pid::rHigh, 12000 },
            { pid::cOn, 1 }, { pid::cThr, -24 }, { pid::cRatio, 2.5f }, { pid::cAtt, 15 }, { pid::cRel, 150 }, { pid::cKnee, 8 }, { pid::cMakeup, 3 },
            { pid::dOn, 1 }, { pid::dFreq, 7500 }, { pid::dThr, -32 }, { pid::dRange, 6 },
            { pid::lOn, 1 }, { pid::lCeil, -3 } } });

        p.push_back ({ U ("Jen rezonance a sykavky"), {
            { pid::rOn, 1 }, { pid::rDepth, 6 }, { pid::rSens, 5 }, { pid::rSharp, 5 },
            { pid::dOn, 1 }, { pid::dFreq, 6500 }, { pid::dThr, -30 }, { pid::dRange, 6 } } });

        p.push_back ({ U ("Dunění a ruch v pauzách"), {
            { pid::eq (0, "On"), 1 }, { pid::eq (0, "Type"), 3 }, { pid::eq (0, "Freq"), 80 }, { pid::eq (0, "Slope"), 5 },
            { pid::gOn, 1 }, { pid::gThr, -50 }, { pid::gRange, -12 }, { pid::gRatio, 3 }, { pid::gHold, 150 }, { pid::gRel, 250 } } });

        p.push_back ({ U ("Dokončení pro ACX (komprese + limiter)"), {
            { pid::gOn, 1 }, { pid::gThr, -60 }, { pid::gRange, -6 }, { pid::gRatio, 2 },
            { pid::cOn, 1 }, { pid::cThr, -22 }, { pid::cRatio, 2 }, { pid::cAtt, 15 }, { pid::cRel, 150 }, { pid::cKnee, 8 }, { pid::cMakeup, 4 },
            { pid::lOn, 1 }, { pid::lCeil, -3 }, { pid::lRel, 80 } } });

        return p;
    }();
    return presets;
}

void applyFactoryPreset (juce::AudioProcessorValueTreeState& apvts, const FactoryPreset& p)
{
    for (auto* param : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
            rp->setValueNotifyingHost (rp->getDefaultValue());

    for (auto& [id, value] : p.values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (value));
}

juce::File userPresetFolder()
{
    auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                 .getChildFile ("Narrator Suite").getChildFile ("Presets");
    f.createDirectory();
    return f;
}
} // namespace ns
