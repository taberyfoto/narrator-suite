#pragma once

#include "PluginProcessor.h"
#include "gui/Theme.h"
#include "gui/Controls.h"
#include "gui/EQGraph.h"
#include "gui/Meters.h"
#include "gui/Panels.h"

namespace ns
{
class NarratorSuiteEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NarratorSuiteEditor (NarratorSuiteProcessor&);
    ~NarratorSuiteEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseW = 1280, baseH = 724;

    /** 0 Pauzy, 1 EQ, 2 Rezonance, 3 Komprese, 4 De-esser, 5 Limiter */
    void selectModule (int index);

private:
    class Content : public juce::Component
    {
    public:
        explicit Content (NarratorSuiteEditor& e) : owner (e) {}
        void paint (juce::Graphics& g) override { owner.paintContent (g); }
        void resized() override { owner.layoutContent(); }
        NarratorSuiteEditor& owner;
    };

    void paintContent (juce::Graphics&);
    void layoutContent();
    void timerCallback() override;
    void refreshPresetList();
    void presetChosen();
    void savePreset();
    void loadPresetFile();
    void updateABButtons();

    NarratorSuiteProcessor& proc;
    theme::LookAndFeel lnf;
    Content content { *this };
    juce::TooltipWindow tooltips { this, 600 };

    // header
    juce::ComboBox presetBox;
    juce::TextButton saveBtn { U ("Uložit…") }, loadBtn { U ("Načíst…") };
    juce::TextButton aBtn { "A" }, bBtn { "B" }, copyBtn { U ("A→B") };
    juce::Label latencyLabel;

    EQGraph graph;
    LevelBars inBars, outBars;
    LoudnessPanel loudnessPanel;
    Knob inGain { U ("Vstup") }, outGain { U ("Výstup") };

    // chain + panels
    juce::OwnedArray<ModuleCard> cards;
    GatePanel gatePanel;
    EQPanel eqPanel;
    ResonancePanel resPanel;
    CompressorPanel compPanel;
    DeEsserPanel deessPanel;
    LimiterPanel limPanel;
    std::array<ModulePanel*, 6> panels {};
    int currentModule = 1;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::Array<juce::File> userPresetFiles;
    int lastLatency = -1;
    int lastSlot = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NarratorSuiteEditor)
};
} // namespace ns
