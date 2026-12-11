#pragma once

#include "../PluginProcessor.h"
#include "../dsp/FFT.h"
#include "Theme.h"

namespace ns
{
/** Frequency display: spectrum analyzer, EQ curve with draggable band nodes and the live
    reduction curve of the resonance suppressor. */
class EQGraph : public juce::Component, private juce::Timer
{
public:
    explicit EQGraph (NarratorSuiteProcessor& p);
    ~EQGraph() override;

    std::function<void (int)> onBandSelected;
    void setSelectedBand (int b);
    int getSelectedBand() const noexcept { return selected; }

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    struct Analyzer
    {
        std::vector<float> ring;
        int writePos = 0;
        std::vector<float> displayDb;
        bool hasData = false;
    };

    void timerCallback() override;
    void pullAnalyzer (SpectrumFifo& fifo, Analyzer& a);
    void computeSpectrum (Analyzer& a);

    juce::Rectangle<float> plotArea() const;
    float xForFreq (double f) const;
    double freqForX (float x) const;
    float yForGain (double db) const;
    double gainForY (float y) const;
    float yForSpec (double db) const;

    juce::Point<float> nodePosition (int band, const EQBandSettings& s) const;
    int hitTestNode (juce::Point<float> pos) const;
    void setParam (int band, const char* what, float realValue);
    float getParam (int band, const char* what) const;
    juce::RangedAudioParameter* param (int band, const char* what) const;
    void showBandMenu (int band);

    NarratorSuiteProcessor& proc;
    juce::AudioProcessorValueTreeState& apvts;

    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder;
    FFT fft;
    std::vector<FFT::cpx> fftBuf;
    std::vector<float> window, magDb;
    Analyzer pre, post;

    int selected = 0, hover = -1, dragging = -1;
    bool fineDrag = false;
    juce::Point<float> dragStartPos;
    float dragStartFreq = 1000.0f, dragStartGain = 0.0f;
    bool listening = false;

    static constexpr double minF = 20.0, maxF = 20000.0, maxDb = 24.0;
    static constexpr double specTop = 0.0, specBottom = -96.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EQGraph)
};
} // namespace ns
