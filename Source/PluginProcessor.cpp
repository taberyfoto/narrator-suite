#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace ns
{
NarratorSuiteProcessor::NarratorSuiteProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "NarratorSuite", createParameterLayout())
{
    inGain = p (pid::inGain); outGain = p (pid::outGain); dualMono = p (pid::dualMono);
    gOn = p (pid::gOn); gThr = p (pid::gThr); gRange = p (pid::gRange); gRatio = p (pid::gRatio);
    gAtt = p (pid::gAtt); gHold = p (pid::gHold); gRel = p (pid::gRel);
    eqOn = p (pid::eqOn);
    for (int b = 0; b < numEQBands; ++b)
    {
        auto& bp = bandParams[(size_t) b];
        bp.on = p (pid::eq (b, "On")); bp.type = p (pid::eq (b, "Type")); bp.freq = p (pid::eq (b, "Freq"));
        bp.gain = p (pid::eq (b, "Gain")); bp.q = p (pid::eq (b, "Q")); bp.slope = p (pid::eq (b, "Slope"));
        bp.dyn = p (pid::eq (b, "Dyn")); bp.thr = p (pid::eq (b, "Thr")); bp.range = p (pid::eq (b, "Range"));
        bp.ratio = p (pid::eq (b, "Ratio")); bp.att = p (pid::eq (b, "Att")); bp.rel = p (pid::eq (b, "Rel"));
    }
    rOn = p (pid::rOn); rDepth = p (pid::rDepth); rSens = p (pid::rSens); rSharp = p (pid::rSharp);
    rAtt = p (pid::rAtt); rRel = p (pid::rRel); rLow = p (pid::rLow); rHigh = p (pid::rHigh);
    rMix = p (pid::rMix); rDelta = p (pid::rDelta); rQuality = p (pid::rQuality);
    cOn = p (pid::cOn); cThr = p (pid::cThr); cRatio = p (pid::cRatio); cAtt = p (pid::cAtt);
    cRel = p (pid::cRel); cKnee = p (pid::cKnee); cMakeup = p (pid::cMakeup); cMix = p (pid::cMix);
    dOn = p (pid::dOn); dFreq = p (pid::dFreq); dThr = p (pid::dThr); dRange = p (pid::dRange);
    dMode = p (pid::dMode); dListen = p (pid::dListen);
    lOn = p (pid::lOn); lCeil = p (pid::lCeil); lRel = p (pid::lRel);

    slotA = apvts.copyState();
    slotB = apvts.copyState();

    // sensible defaults so that the DSP objects are usable before prepareToPlay
    res.prepare (48000.0, 1);
    lim.prepare (48000.0);
}

bool NarratorSuiteProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (in != out)
        return false;
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

EQBandSettings NarratorSuiteProcessor::readBand (int b) const noexcept
{
    const auto& bp = bandParams[(size_t) b];
    EQBandSettings s;
    s.on = bp.on->load() > 0.5f;
    s.type = (FilterType) juce::jlimit (0, 5, (int) bp.type->load());
    s.freq = bp.freq->load();
    s.gainDb = bp.gain->load();
    s.q = bp.q->load();
    s.slope = (int) bp.slope->load();
    s.dynamic = bp.dyn->load() > 0.5f;
    s.thresholdDb = bp.thr->load();
    s.rangeDb = bp.range->load();
    s.ratio = bp.ratio->load();
    s.attackMs = bp.att->load();
    s.releaseMs = bp.rel->load();
    return s;
}

void NarratorSuiteProcessor::prepareToPlay (double sampleRate, int)
{
    fs = sampleRate;
    currentSampleRate.store (sampleRate);

    for (int b = 0; b < numEQBands; ++b)
        eq.setBand (b, readBand (b));
    eq.prepare (sampleRate);
    gate.prepare (sampleRate);
    lastResQuality = (int) rQuality->load();
    res.prepare (sampleRate, lastResQuality);
    comp.prepare (sampleRate);
    deess.prepare (sampleRate);
    lim.prepare (sampleRate);
    inMeter.prepare (sampleRate);
    outMeter.prepare (sampleRate);
    loudness.prepare (sampleRate);

    dryScratch.setSize (2, chunkSize, false, true, false);
    fadeStep = 1.0f / (0.03f * (float) sampleRate);

    fGate.wet = gOn->load() > 0.5f ? 1.0f : 0.0f;
    fEq.wet = eqOn->load() > 0.5f ? 1.0f : 0.0f;
    fComp.wet = cOn->load() > 0.5f ? 1.0f : 0.0f;
    fDeess.wet = dOn->load() > 0.5f ? 1.0f : 0.0f;

    inGainSm.reset (sampleRate, 0.03);
    outGainSm.reset (sampleRate, 0.03);
    inGainSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inGain->load()));
    outGainSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outGain->load()));

    resWasOn = rOn->load() > 0.5f;
    limWasOn = lOn->load() > 0.5f;
    setLatencySamples ((resWasOn ? res.getLatencySamples() : 0) + (limWasOn ? lim.getLatencySamples() : 0));
}

void NarratorSuiteProcessor::updateLatency (bool resOn, bool limOn)
{
    const int lat = (resOn ? res.getLatencySamples() : 0) + (limOn ? lim.getLatencySamples() : 0);
    if (lat != getLatencySamples())
        setLatencySamples (lat);
}

template <typename Proc, typename ResetFn>
void NarratorSuiteProcessor::fadeModule (ModuleFade& f, bool on, float* const* ch, int numCh, int n,
                                         Proc&& proc, ResetFn&& resetFn)
{
    const float target = on ? 1.0f : 0.0f;

    if (! f.active() && ! on)
        return;

    if (! f.active() && on)
        resetFn();   // start fresh

    if (f.wet == target)
    {
        proc (ch, numCh, n);
        return;
    }

    // cross-fade between unprocessed and processed signal
    for (int c = 0; c < numCh; ++c)
        dryScratch.copyFrom (c, 0, ch[c], n);
    proc (ch, numCh, n);
    for (int i = 0; i < n; ++i)
    {
        f.wet = on ? std::min (1.0f, f.wet + fadeStep) : std::max (0.0f, f.wet - fadeStep);
        for (int c = 0; c < numCh; ++c)
        {
            const float d = dryScratch.getSample (c, i);
            ch[c][i] = d + f.wet * (ch[c][i] - d);
        }
    }
}

void NarratorSuiteProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    for (int c = numIn; c < numOut; ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    const int numCh = juce::jmin (2, numIn, buffer.getNumChannels());
    if (numCh <= 0)
        return;

    // ---- read parameters once per block
    {
        ExpanderSettings g;
        g.thresholdDb = gThr->load(); g.rangeDb = gRange->load(); g.ratio = gRatio->load();
        g.attackMs = gAtt->load(); g.holdMs = gHold->load(); g.releaseMs = gRel->load();
        gate.setSettings (g);

        for (int b = 0; b < numEQBands; ++b)
            eq.setBand (b, readBand (b));
        eq.setListenBand (eqListenBand.load());

        ResonanceSettings r;
        r.depthDb = rDepth->load(); r.sensitivity = rSens->load(); r.sharpness = rSharp->load();
        r.attackMs = rAtt->load(); r.releaseMs = rRel->load(); r.lowHz = rLow->load(); r.highHz = rHigh->load();
        r.mix = rMix->load() * 0.01f; r.delta = rDelta->load() > 0.5f;
        res.setSettings (r);

        CompressorSettings c;
        c.thresholdDb = cThr->load(); c.ratio = cRatio->load(); c.attackMs = cAtt->load(); c.releaseMs = cRel->load();
        c.kneeDb = cKnee->load(); c.makeupDb = cMakeup->load(); c.mix = cMix->load() * 0.01f;
        comp.setSettings (c);

        DeEsserSettings d;
        d.freq = dFreq->load(); d.thresholdDb = dThr->load(); d.rangeDb = dRange->load();
        d.splitBand = (int) dMode->load() == 0; d.listen = dListen->load() > 0.5f;
        deess.setSettings (d);

        LimiterSettings l;
        l.ceilingDb = lCeil->load(); l.releaseMs = lRel->load();
        lim.setSettings (l);

        loudness.setDualMono (dualMono->load() > 0.5f);
        inGainSm.setTargetValue (juce::Decibels::decibelsToGain (inGain->load()));
        outGainSm.setTargetValue (juce::Decibels::decibelsToGain (outGain->load()));
    }

    // ---- latency modules: switching them changes the reported latency
    const bool resOn = rOn->load() > 0.5f;
    const bool limOn = lOn->load() > 0.5f;
    const int quality = (int) rQuality->load();
    if (quality != lastResQuality)
    {
        lastResQuality = quality;
        res.setQuality (quality);
    }
    if (resOn && ! resWasOn) res.reset();
    if (limOn && ! limWasOn) lim.reset();
    resWasOn = resOn;
    limWasOn = limOn;
    updateLatency (resOn, limOn);

    // ---- process in chunks
    const int total = buffer.getNumSamples();
    for (int start = 0; start < total; start += chunkSize)
    {
        const int n = juce::jmin (chunkSize, total - start);
        float* ch[2] = { buffer.getWritePointer (0, start), numCh > 1 ? buffer.getWritePointer (1, start) : nullptr };
        processChunk (ch, numCh, n);
    }
}

void NarratorSuiteProcessor::processChunk (float* const* ch, int numCh, int n)
{
    // input gain
    for (int i = 0; i < n; ++i)
    {
        const float g = inGainSm.getNextValue();
        for (int c = 0; c < numCh; ++c)
            ch[c][i] *= g;
    }

    inMeter.process (ch, numCh, n);
    preFifo.push (ch, numCh, n);

    fadeModule (fGate, gOn->load() > 0.5f, ch, numCh, n,
                [this] (float* const* c, int nc, int ns_) { gate.process (c, nc, ns_); },
                [this] { gate.reset(); });

    fadeModule (fEq, eqOn->load() > 0.5f, ch, numCh, n,
                [this] (float* const* c, int nc, int ns_) { eq.process (c, nc, ns_); },
                [this] { eq.reset(); });

    if (rOn->load() > 0.5f)
        res.process (ch, numCh, n);

    fadeModule (fComp, cOn->load() > 0.5f, ch, numCh, n,
                [this] (float* const* c, int nc, int ns_) { comp.process (c, nc, ns_); },
                [this] { comp.reset(); });

    fadeModule (fDeess, dOn->load() > 0.5f, ch, numCh, n,
                [this] (float* const* c, int nc, int ns_) { deess.process (c, nc, ns_); },
                [this] { deess.reset(); });

    // output gain before the limiter so that the ceiling is always respected
    for (int i = 0; i < n; ++i)
    {
        const float g = outGainSm.getNextValue();
        for (int c = 0; c < numCh; ++c)
            ch[c][i] *= g;
    }

    if (lOn->load() > 0.5f)
        lim.process (ch, numCh, n);

    outMeter.process (ch, numCh, n);
    loudness.process (ch, numCh, n);
    postFifo.push (ch, numCh, n);
}

//==============================================================================
juce::AudioProcessorEditor* NarratorSuiteProcessor::createEditor()
{
    return new NarratorSuiteEditor (*this);
}

void NarratorSuiteProcessor::switchToSlot (int slot)
{
    if (slot == currentSlot)
        return;
    (currentSlot == 0 ? slotA : slotB) = apvts.copyState();
    currentSlot = slot;
    auto& target = (slot == 0 ? slotA : slotB);
    if (target.isValid())
        apvts.replaceState (target.createCopy());
}

void NarratorSuiteProcessor::copyCurrentToOtherSlot()
{
    (currentSlot == 0 ? slotB : slotA) = apvts.copyState();
}

void NarratorSuiteProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::ValueTree extra ("Extra");
    extra.setProperty ("preset", presetName, nullptr);
    extra.setProperty ("slot", currentSlot, nullptr);
    extra.setProperty ("w", editorWidth, nullptr);
    extra.setProperty ("h", editorHeight, nullptr);
    // the inactive A/B slot is stored too
    auto other = (currentSlot == 0 ? slotB : slotA);
    if (other.isValid())
    {
        juce::ValueTree o ("OtherSlot");
        o.appendChild (other.createCopy(), nullptr);
        extra.appendChild (o, nullptr);
    }
    state.removeChild (state.getChildWithName ("Extra"), nullptr);
    state.appendChild (extra, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void NarratorSuiteProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    auto extra = state.getChildWithName ("Extra");
    state.removeChild (extra, nullptr);
    apvts.replaceState (state);

    if (extra.isValid())
    {
        presetName = extra.getProperty ("preset").toString();
        currentSlot = (int) extra.getProperty ("slot", 0);
        editorWidth = (int) extra.getProperty ("w", 0);
        editorHeight = (int) extra.getProperty ("h", 0);
        auto o = extra.getChildWithName ("OtherSlot");
        auto current = apvts.copyState();
        juce::ValueTree other = o.isValid() && o.getNumChildren() > 0 ? o.getChild (0).createCopy() : current.createCopy();
        slotA = currentSlot == 0 ? current : other;
        slotB = currentSlot == 0 ? other : current;
    }
}
} // namespace ns

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ns::NarratorSuiteProcessor();
}
