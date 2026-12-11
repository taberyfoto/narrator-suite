#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "SpectrumFifo.h"
#include "dsp/DynamicEQ.h"
#include "dsp/ResonanceSuppressor.h"
#include "dsp/Dynamics.h"
#include "dsp/Loudness.h"

namespace ns
{
/** Smooth on/off switching for a module without latency. */
struct ModuleFade
{
    float wet = 0.0f;
    bool active() const noexcept { return wet > 0.0f; }
};

class NarratorSuiteProcessor : public juce::AudioProcessor
{
public:
    NarratorSuiteProcessor();
    ~NarratorSuiteProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Narrator Suite"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    juce::AudioProcessorValueTreeState apvts;

    // DSP (public for the editor's read-only displays)
    DynamicEQ eq;
    Expander gate;
    ResonanceSuppressor res;
    Compressor comp;
    DeEsser deess;
    Limiter lim;
    LevelMeter inMeter, outMeter;
    LoudnessMeter loudness;
    SpectrumFifo preFifo, postFifo;

    std::atomic<int> eqListenBand { -1 };     // set by the editor (momentary band solo)
    std::atomic<double> currentSampleRate { 48000.0 };

    /** Collects the current EQ band settings from the parameters (message or audio thread). */
    EQBandSettings readBand (int band) const noexcept;

    // A/B comparison and preset bookkeeping (message thread only)
    juce::ValueTree slotA, slotB;
    int currentSlot = 0;
    juce::String presetName;
    int editorWidth = 0, editorHeight = 0;

    void switchToSlot (int slot);
    void copyCurrentToOtherSlot();

private:
    struct BandParams
    {
        std::atomic<float>* on {}, *type {}, *freq {}, *gain {}, *q {}, *slope {}, *dyn {}, *thr {}, *range {}, *ratio {}, *att {}, *rel {};
    };

    std::atomic<float>* p (const juce::String& id) const { return apvts.getRawParameterValue (id); }
    void processChunk (float* const* ch, int numCh, int n);
    template <typename Proc, typename ResetFn>
    void fadeModule (ModuleFade& f, bool on, float* const* ch, int numCh, int n, Proc&& proc, ResetFn&& resetFn);
    void updateLatency (bool resOn, bool limOn);

    std::array<BandParams, numEQBands> bandParams;
    std::atomic<float> *inGain {}, *outGain {}, *dualMono {};
    std::atomic<float> *gOn {}, *gThr {}, *gRange {}, *gRatio {}, *gAtt {}, *gHold {}, *gRel {};
    std::atomic<float> *eqOn {};
    std::atomic<float> *rOn {}, *rDepth {}, *rSens {}, *rSharp {}, *rAtt {}, *rRel {}, *rLow {}, *rHigh {}, *rMix {}, *rDelta {}, *rQuality {};
    std::atomic<float> *cOn {}, *cThr {}, *cRatio {}, *cAtt {}, *cRel {}, *cKnee {}, *cMakeup {}, *cMix {};
    std::atomic<float> *dOn {}, *dFreq {}, *dThr {}, *dRange {}, *dMode {}, *dListen {};
    std::atomic<float> *lOn {}, *lCeil {}, *lRel {};

    static constexpr int chunkSize = 512;
    juce::AudioBuffer<float> dryScratch;
    ModuleFade fGate, fEq, fComp, fDeess;
    bool resWasOn = false, limWasOn = false;
    int lastResQuality = -1;
    juce::LinearSmoothedValue<float> inGainSm, outGainSm;
    double fs = 48000.0;
    float fadeStep = 0.001f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NarratorSuiteProcessor)
};
} // namespace ns
