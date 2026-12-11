// Renders the editor with a simulated narrator voice running through it (for visual checks).
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/Presets.h"
#include <random>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::String ("/tmp/shots"));
    outDir.createDirectory();

    auto proc = std::make_unique<ns::NarratorSuiteProcessor>();
    const double fs = 48000.0; const int bs = 480;
    proc->setPlayConfigDetails (1, 1, fs, bs);
    ns::applyFactoryPreset (proc->apvts, ns::factoryPresets()[1]);
    proc->apvts.getParameter (ns::pid::eq (3, "On"))->setValueNotifyingHost (1.0f);
    proc->apvts.getParameter (ns::pid::eq (3, "Freq"))->setValueNotifyingHost (proc->apvts.getParameter (ns::pid::eq (3, "Freq"))->convertTo0to1 (650.0f));
    proc->apvts.getParameter (ns::pid::eq (3, "Gain"))->setValueNotifyingHost (proc->apvts.getParameter (ns::pid::eq (3, "Gain"))->convertTo0to1 (-3.0f));
    proc->apvts.getParameter (ns::pid::eq (3, "Q"))->setValueNotifyingHost (proc->apvts.getParameter (ns::pid::eq (3, "Q"))->convertTo0to1 (3.0f));
    proc->prepareToPlay (fs, bs);

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
    auto* nsEd = dynamic_cast<ns::NarratorSuiteEditor*> (ed.get());
    ed->setSize (ns::NarratorSuiteEditor::baseW, ns::NarratorSuiteEditor::baseH);

    std::mt19937 rng (7);
    std::normal_distribution<float> nd (0.0f, 1.0f);
    double t = 0.0, phase = 0.0;
    float lp = 0.0f;
    juce::AudioBuffer<float> buf (1, bs);
    juce::MidiBuffer midi;

    auto run = [&] (double seconds)
    {
        const int blocks = (int) (seconds * fs / bs);
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < bs; ++i)
            {
                // syllable-like envelope, gliding f0, formant-ish spectrum, room resonance at 2.9 kHz, sibilants
                const double syl = std::fmod (t, 0.32);
                const float env = (float) (syl < 0.24 ? std::sin (juce::MathConstants<double>::pi * syl / 0.24) : 0.0);
                const double f0 = 115.0 + 20.0 * std::sin (t * 2.1);
                phase += f0 / fs;
                float v = 0.0f;
                for (int h = 1; h < 80; ++h)
                {
                    const double f = f0 * h;
                    if (f > 16000.0) break;
                    const double form = 1.0 / (1.0 + std::pow ((f - 500.0) / 250.0, 2)) + 0.6 / (1.0 + std::pow ((f - 1500.0) / 300.0, 2))
                                      + 0.35 / (1.0 + std::pow ((f - 2500.0) / 400.0, 2)) + 0.5 / (1.0 + std::pow ((f - 2900.0) / 60.0, 2));
                    v += (float) ((0.35 / h + 0.05) * form * std::sin (2.0 * juce::MathConstants<double>::pi * phase * h));
                }
                const bool sib = std::fmod (t, 1.6) > 1.45;
                lp += 0.7f * (nd (rng) - lp);
                const float s = sib ? (nd (rng) - lp) * 0.15f : 0.0f;
                buf.setSample (0, i, 0.25f * env * v + s + nd (rng) * 0.0008f);
                t += 1.0 / fs;
            }
            proc->processBlock (buf, midi);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (2);
        }
    };

    run (4.0);
    const char* names[] = { "pauzy", "eq", "rezonance", "komprese", "deesser", "limiter" };
    for (int m = 0; m < 6; ++m)
    {
        nsEd->selectModule (m);
        run (0.6);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream out (outDir.getChildFile (juce::String ("ui_") + juce::String (m) + "_" + names[m] + ".png"));
        out.setPosition (0); out.truncate();
        juce::PNGImageFormat().writeImageToStream (img, out);
    }
    // smaller window size
    ed->setSize (800, juce::roundToInt (800.0 * ns::NarratorSuiteEditor::baseH / ns::NarratorSuiteEditor::baseW));
    nsEd->selectModule (1);
    run (0.3);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::FileOutputStream out (outDir.getChildFile ("ui_small.png"));
    out.setPosition (0); out.truncate();
    juce::PNGImageFormat().writeImageToStream (img, out);

    ed.reset();
    proc->releaseResources();
    std::printf ("screenshots written to %s\n", outDir.getFullPathName().toRawUTF8());
    return 0;
}
