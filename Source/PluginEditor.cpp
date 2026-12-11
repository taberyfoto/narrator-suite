#include "PluginEditor.h"
#include "Presets.h"

namespace ns
{
namespace
{
    const char* moduleNames[] = { "Pauzy", "EQ", "Rezonance", "Komprese", "De-esser", "Limiter" };
}

NarratorSuiteEditor::NarratorSuiteEditor (NarratorSuiteProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      graph (p),
      inBars (p.inMeter, U ("VSTUP")), outBars (p.outMeter, U ("VÝSTUP")),
      loudnessPanel (p),
      gatePanel (p.apvts), eqPanel (p), resPanel (p), compPanel (p.apvts), deessPanel (p.apvts), limPanel (p.apvts)
{
    setLookAndFeel (&lnf);
    tooltips.setLookAndFeel (&lnf);
    addAndMakeVisible (content);

    // ---- header
    presetBox.setTextWhenNothingSelected (U ("Předvolby…"));
    presetBox.onChange = [this] { presetChosen(); };
    presetBox.setTooltip (U ("Předvolby jsou výchozí body - vždy je dolaď podle konkrétního hlasu a mikrofonu."));
    content.addAndMakeVisible (presetBox);
    saveBtn.onClick = [this] { savePreset(); };
    loadBtn.onClick = [this] { loadPresetFile(); };
    saveBtn.setTooltip (U ("Uloží aktuální nastavení jako vlastní předvolbu."));
    loadBtn.setTooltip (U ("Načte předvolbu ze souboru."));
    content.addAndMakeVisible (saveBtn);
    content.addAndMakeVisible (loadBtn);

    aBtn.onClick = [this] { proc.switchToSlot (0); updateABButtons(); };
    bBtn.onClick = [this] { proc.switchToSlot (1); updateABButtons(); };
    copyBtn.onClick = [this] { proc.copyCurrentToOtherSlot(); };
    aBtn.setTooltip (U ("Porovnání A/B: dvě nezávislá nastavení, mezi kterými můžeš přepínat."));
    bBtn.setTooltip (aBtn.getTooltip());
    copyBtn.setTooltip (U ("Zkopíruje aktuální nastavení do druhé paměti."));
    for (auto* b : { &aBtn, &bBtn, &copyBtn })
        content.addAndMakeVisible (b);
    updateABButtons();

    latencyLabel.setFont (theme::font (12.0f));
    latencyLabel.setColour (juce::Label::textColourId, theme::textDim);
    latencyLabel.setJustificationType (juce::Justification::centredRight);
    latencyLabel.setTooltip (U ("Celková latence pluginu. Rezonance a limiter potřebují latenci; "
                                "když je vypneš, je latence nulová (vhodné pro nahrávání s odposlechem přes plugin)."));
    content.addAndMakeVisible (latencyLabel);

    // ---- graph & meters
    content.addAndMakeVisible (graph);
    content.addAndMakeVisible (inBars);
    content.addAndMakeVisible (outBars);
    content.addAndMakeVisible (loudnessPanel);
    inGain.attach (p.apvts, pid::inGain);
    outGain.attach (p.apvts, pid::outGain);
    inGain.setHelp (U ("Vstupní zisk před všemi moduly."));
    outGain.setHelp (U ("Výstupní zisk (před limiterem, takže strop limiteru platí vždy)."));
    content.addAndMakeVisible (inGain);
    content.addAndMakeVisible (outGain);

    graph.onBandSelected = [this] (int b) { eqPanel.setBand (b); selectModule (1); };
    eqPanel.onBandChosen = [this] (int b) { graph.setSelectedBand (b); };

    // ---- chain strip
    const juce::Colour cols[] = { theme::good, theme::accent, theme::resonance, theme::warn, juce::Colour (0xffb197fc), theme::bad };
    const juce::String powerIds[] = { pid::gOn, pid::eqOn, pid::rOn, pid::cOn, pid::dOn, pid::lOn };
    for (int i = 0; i < 6; ++i)
    {
        auto* c = cards.add (new ModuleCard (U (moduleNames[i]), cols[i]));
        c->attachPower (p.apvts, powerIds[i]);
        c->onClick = [this, i] { selectModule (i); };
        content.addAndMakeVisible (c);
    }

    panels = { &gatePanel, &eqPanel, &resPanel, &compPanel, &deessPanel, &limPanel };
    for (auto* pnl : panels)
        content.addChildComponent (pnl);

    refreshPresetList();

    const int savedWidth = proc.editorWidth;   // read before the resize limits trigger resized()
    setResizable (true, true);
    setResizeLimits (baseW * 6 / 10, baseH * 6 / 10, baseW * 2, baseH * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseW / (double) baseH);

    const int w = savedWidth >= baseW * 6 / 10 ? juce::jmin (savedWidth, baseW * 2) : baseW;
    setSize (w, juce::roundToInt (w * (double) baseH / baseW));
    selectModule (1);
    startTimerHz (30);
}

NarratorSuiteEditor::~NarratorSuiteEditor()
{
    stopTimer();
    proc.eqListenBand.store (-1);
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void NarratorSuiteEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);
}

void NarratorSuiteEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseW;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale (scale));
    proc.editorWidth = getWidth();
    proc.editorHeight = getHeight();
}

void NarratorSuiteEditor::paintContent (juce::Graphics& g)
{
    g.fillAll (theme::bg);

    // title
    g.setColour (theme::text);
    g.setFont (theme::font (20.0f, true));
    g.drawText ("NARRATOR SUITE", 16, 10, 220, 28, juce::Justification::centredLeft);
    g.setColour (theme::textDim);
    g.setFont (theme::font (12.0f));
    g.drawText (U ("hlas pro audioknihy"), 200, 14, 160, 22, juce::Justification::centredLeft);

    // right column background
    auto col = juce::Rectangle<float> (1106.0f, 56.0f, 166.0f, (float) baseH - 64.0f);
    g.setColour (theme::panel);
    g.fillRoundedRectangle (col, 6.0f);

    // arrows between chain cards
    g.setColour (theme::textDim.withAlpha (0.6f));
    for (int i = 0; i + 1 < cards.size(); ++i)
    {
        const auto a = cards[i]->getBounds();
        const float x = (float) a.getRight() + 3.0f, y = (float) a.getCentreY();
        juce::Path arrow;
        arrow.addTriangle (x, y - 5.0f, x, y + 5.0f, x + 7.0f, y);
        g.fillPath (arrow);
    }
}

void NarratorSuiteEditor::layoutContent()
{
    // header
    presetBox.setBounds (370, 12, 300, 26);
    saveBtn.setBounds (678, 12, 80, 26);
    loadBtn.setBounds (762, 12, 80, 26);
    aBtn.setBounds (866, 12, 34, 26);
    bBtn.setBounds (902, 12, 34, 26);
    copyBtn.setBounds (940, 12, 50, 26);
    latencyLabel.setBounds (1000, 12, 268, 26);

    // graph
    graph.setBounds (8, 56, 1090, 400);

    // chain strip
    const int cardW = 170, gap = 14;
    for (int i = 0; i < cards.size(); ++i)
        cards[i]->setBounds (8 + i * (cardW + gap), 464, cardW, 48);

    // module panels
    for (auto* pnl : panels)
        pnl->setBounds (8, 520, 1090, baseH - 528);

    // right column
    auto col = juce::Rectangle<int> (1106, 56, 166, baseH - 64).reduced (10, 8);
    auto bars = col.removeFromTop (220);
    inBars.setBounds (bars.removeFromLeft (bars.getWidth() / 2).reduced (6, 0));
    outBars.setBounds (bars.reduced (6, 0));
    col.removeFromTop (12);
    loudnessPanel.setBounds (col.removeFromTop (262));
    auto knobs = col.removeFromBottom (104);
    inGain.setBounds (knobs.removeFromLeft (knobs.getWidth() / 2));
    outGain.setBounds (knobs);
}

void NarratorSuiteEditor::selectModule (int index)
{
    currentModule = juce::jlimit (0, 5, index);
    for (int i = 0; i < 6; ++i)
    {
        panels[(size_t) i]->setVisible (i == currentModule);
        cards[i]->setSelected (i == currentModule);
    }
}

void NarratorSuiteEditor::timerCallback()
{
    inBars.update();
    outBars.update();
    loudnessPanel.repaint();

    const float gGr = proc.gate.meter.readAndReset();
    const float cGr = proc.comp.meter.readAndReset();
    const float dGr = proc.deess.meter.readAndReset();
    const float lGr = proc.lim.meter.readAndReset();
    float eqGr = 0.0f;
    for (int b = 0; b < numEQBands; ++b)
        eqGr = std::min (eqGr, proc.eq.getDynamicGainDb (b));
    const float rGr = proc.apvts.getRawParameterValue (pid::rOn)->load() > 0.5f ? -proc.res.getMaxReductionDb() : 0.0f;

    const float vals[] = { gGr, eqGr, rGr, cGr, dGr, lGr };
    const float maxes[] = { 24.0f, 12.0f, 12.0f, 12.0f, 12.0f, 6.0f };
    for (int i = 0; i < 6; ++i)
        cards[i]->setGainReduction (vals[i], maxes[i]);
    gatePanel.setGainReduction (gGr);
    compPanel.setGainReduction (cGr);
    deessPanel.setGainReduction (dGr);
    limPanel.setGainReduction (lGr);

    const int lat = proc.getLatencySamples();
    if (lat != lastLatency)
    {
        lastLatency = lat;
        const double fs = proc.currentSampleRate.load();
        latencyLabel.setText (U ("Latence: ") + juce::String (lat) + U (" vz. (")
                                  + juce::String (1000.0 * lat / fs, 1) + " ms)", juce::dontSendNotification);
    }
    if (lastSlot != proc.currentSlot)
        updateABButtons();
}

void NarratorSuiteEditor::updateABButtons()
{
    lastSlot = proc.currentSlot;
    aBtn.setToggleState (proc.currentSlot == 0, juce::dontSendNotification);
    bBtn.setToggleState (proc.currentSlot == 1, juce::dontSendNotification);
    copyBtn.setButtonText (proc.currentSlot == 0 ? U ("A→B") : U ("B→A"));
}

//==============================================================================
void NarratorSuiteEditor::refreshPresetList()
{
    presetBox.clear (juce::dontSendNotification);
    const auto& fp = factoryPresets();
    presetBox.addSectionHeading (U ("Výchozí předvolby"));
    for (int i = 0; i < (int) fp.size(); ++i)
        presetBox.addItem (fp[(size_t) i].name, i + 1);

    userPresetFiles.clear();
    for (const auto& entry : juce::RangedDirectoryIterator (userPresetFolder(), false, "*.nspreset"))
        userPresetFiles.add (entry.getFile());
    userPresetFiles.sort();
    if (! userPresetFiles.isEmpty())
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading (U ("Moje předvolby"));
        for (int i = 0; i < userPresetFiles.size(); ++i)
            presetBox.addItem (userPresetFiles[i].getFileNameWithoutExtension(), 1000 + i);
    }

    // show the current preset name without triggering a change
    for (int i = 0; i < presetBox.getNumItems(); ++i)
        if (presetBox.getItemText (i) == proc.presetName)
            presetBox.setSelectedItemIndex (i, juce::dontSendNotification);
}

void NarratorSuiteEditor::presetChosen()
{
    const int id = presetBox.getSelectedId();
    if (id <= 0)
        return;
    if (id < 1000)
    {
        const auto& fp = factoryPresets();
        const auto& preset = fp[(size_t) (id - 1)];
        applyFactoryPreset (proc.apvts, preset);
        proc.presetName = preset.name;
    }
    else
    {
        const auto file = userPresetFiles[id - 1000];
        if (auto xml = juce::XmlDocument::parse (file))
        {
            if (xml->hasTagName (proc.apvts.state.getType()))
            {
                proc.apvts.replaceState (juce::ValueTree::fromXml (*xml));
                proc.presetName = file.getFileNameWithoutExtension();
            }
        }
    }
}

void NarratorSuiteEditor::savePreset()
{
    chooser = std::make_unique<juce::FileChooser> (U ("Uložit předvolbu"), userPresetFolder().getChildFile ("Moje nastaveni.nspreset"), "*.nspreset");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
    {
        auto file = fc.getResult();
        if (file == juce::File())
            return;
        file = file.withFileExtension (".nspreset");
        if (auto xml = proc.apvts.copyState().createXml())
            if (xml->writeTo (file))
            {
                proc.presetName = file.getFileNameWithoutExtension();
                refreshPresetList();
            }
    });
}

void NarratorSuiteEditor::loadPresetFile()
{
    chooser = std::make_unique<juce::FileChooser> (U ("Načíst předvolbu"), userPresetFolder(), "*.nspreset");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
    {
        const auto file = fc.getResult();
        if (! file.existsAsFile())
            return;
        if (auto xml = juce::XmlDocument::parse (file))
            if (xml->hasTagName (proc.apvts.state.getType()))
            {
                proc.apvts.replaceState (juce::ValueTree::fromXml (*xml));
                proc.presetName = file.getFileNameWithoutExtension();
                refreshPresetList();
            }
    });
}
} // namespace ns
