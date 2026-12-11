// Narrator Suite - plugin host validation.
// Loads the built VST3 exactly as a DAW would and checks processing, latency, automation,
// state save/restore and editor creation.  Usage: host_test "<path to Narrator Suite.vst3>" [--no-gui]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <random>
#include <cstdio>

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf ("  FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } \
                              else { std::printf ("  ok:   "); std::printf (__VA_ARGS__); std::printf ("\n"); } std::fflush (stdout); } while (0)

using Instance = std::unique_ptr<juce::AudioPluginInstance>;

/** JUCE string ID -> hosted VST3 parameter (VST3 ids are hashes of the JUCE ids). */
static juce::String vstId (const juce::String& juceId)
{
    return juce::String (juce::VST3ClientExtensions::convertJuceParameterId (juceId, true));
}

static juce::AudioProcessorParameter* paramById (juce::AudioPluginInstance& p, const juce::String& id)
{
    const auto want = vstId (id);
    for (auto* prm : p.getParameters())
        if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (prm))
            if (h->getParameterID() == want)
                return prm;
    return nullptr;
}

static void setNorm (juce::AudioPluginInstance& p, const juce::String& id, float v01)
{
    if (auto* prm = paramById (p, id))
        prm->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, v01));
    else
        std::printf ("  (missing parameter %s)\n", id.toRawUTF8());
}

/** Sets a parameter from its text representation, e.g. "-3 dB" or "On". */
static void setText (juce::AudioPluginInstance& p, const juce::String& id, const juce::String& text)
{
    if (auto* prm = paramById (p, id))
        prm->setValueNotifyingHost (prm->getValueForText (text));
}

static void setBool (juce::AudioPluginInstance& p, const juce::String& id, bool b) { setNorm (p, id, b ? 1.0f : 0.0f); }

static Instance load (juce::AudioPluginFormatManager& fm, const juce::PluginDescription& d, double sr, int bs)
{
    juce::String err;
    auto inst = fm.createPluginInstance (d, sr, bs, err);
    if (inst == nullptr)
        std::printf ("  could not create instance: %s\n", err.toRawUTF8());
    return inst;
}

static bool setLayout (juce::AudioPluginInstance& p, int channels)
{
    juce::AudioProcessor::BusesLayout l;
    const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    l.inputBuses.add (set);
    l.outputBuses.add (set);
    return p.setBusesLayout (l);
}

static void allModulesOn (juce::AudioPluginInstance& p)
{
    for (auto id : { "gOn", "eqOn", "rOn", "cOn", "dOn", "lOn" })
        setBool (p, id, true);
    for (int b = 1; b <= 8; ++b)
    {
        setBool (p, "eq" + juce::String (b) + "On", true);
        setBool (p, "eq" + juce::String (b) + "Dyn", b % 2 == 0);
    }
    setText (p, "lCeil", "-3");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    if (argc < 2)
    {
        std::printf ("usage: host_test <plugin.vst3> [--no-gui]\n");
        return 2;
    }
    const juce::String path = juce::String (juce::CharPointer_UTF8 (argv[1]));
    const bool gui = ! (argc > 2 && juce::String (argv[2]) == "--no-gui");

    juce::AudioPluginFormatManager fm;
    juce::addDefaultFormatsToManager (fm);
    juce::VST3PluginFormat vst3;
    juce::OwnedArray<juce::PluginDescription> types;
    vst3.findAllTypesForFile (types, path);
    if (types.isEmpty())
    {
        std::printf ("FAIL: no plugin found in %s\n", path.toRawUTF8());
        return 1;
    }
    const auto desc = *types[0];
    std::printf ("Loaded: %s %s (%s)\n", desc.manufacturerName.toRawUTF8(), desc.name.toRawUTF8(), desc.version.toRawUTF8());

    std::mt19937 rng (42);
    std::uniform_real_distribution<float> u01 (0.0f, 1.0f);
    std::normal_distribution<float> noise (0.0f, 0.25f);

    // ---------------------------------------------------------------- transparency
    std::printf ("[Default state is transparent]\n");
    for (int ch : { 1, 2 })
    {
        auto p = load (fm, desc, 48000, 512);
        if (! p) { ++failures; continue; }
        CHECK (setLayout (*p, ch), "%s layout accepted", ch == 1 ? "mono" : "stereo");
        p->prepareToPlay (48000, 512);
        juce::AudioBuffer<float> buf (ch, 512), ref (ch, 512);
        juce::MidiBuffer midi;
        double maxErr = 0;
        for (int blk = 0; blk < 200; ++blk)
        {
            for (int c = 0; c < ch; ++c)
                for (int i = 0; i < 512; ++i)
                    ref.setSample (c, i, noise (rng));
            buf.makeCopyOf (ref);
            p->processBlock (buf, midi);
            for (int c = 0; c < ch; ++c)
                for (int i = 0; i < 512; ++i)
                    maxErr = std::max (maxErr, (double) std::abs (buf.getSample (c, i) - ref.getSample (c, i)));
        }
        CHECK (maxErr < 1.0e-6, "%s: all modules off -> output identical to input (max diff %.2g)", ch == 1 ? "mono" : "stereo", maxErr);
        CHECK (p->getLatencySamples() == 0, "latency 0 when resonance and limiter are off (%d)", p->getLatencySamples());
        p->releaseResources();
    }

    // ---------------------------------------------------------------- latency
    std::printf ("[Reported latency matches the audio]\n");
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int quality : { 0, 1, 2 })
        {
            auto p = load (fm, desc, sr, 256);
            if (! p) { ++failures; continue; }
            setLayout (*p, 1);
            setBool (*p, "rOn", true);
            setText (*p, "rDepth", "0");
            setNorm (*p, "rQuality", quality / 2.0f);
            setBool (*p, "lOn", true);
            setText (*p, "lCeil", "0");
            p->prepareToPlay (sr, 256);
            juce::AudioBuffer<float> buf (1, 256);
            juce::MidiBuffer midi;
            // one empty block so that parameter changes are picked up
            buf.clear(); p->processBlock (buf, midi);
            const int lat = p->getLatencySamples();
            int found = -1, pos = 0;
            for (int blk = 0; blk < 200 && found < 0; ++blk)
            {
                buf.clear();
                if (blk == 0) buf.setSample (0, 10, 0.5f);
                p->processBlock (buf, midi);
                for (int i = 0; i < 256; ++i)
                    if (found < 0 && std::abs (buf.getSample (0, i)) > 0.25f) found = pos + i;
                pos += 256;
            }
            CHECK (found - 10 == lat, "fs %.0f, resolution %d: impulse delayed by %d, reported %d", sr, quality, found - 10, lat);
        }

    // ---------------------------------------------------------------- stress
    std::printf ("[Stress: all modules, odd block sizes, sample rates, random automation]\n");
    for (int ch : { 1, 2 })
        for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        {
            const int maxBs = 2048;
            auto p = load (fm, desc, sr, maxBs);
            if (! p) { ++failures; continue; }
            setLayout (*p, ch);
            allModulesOn (*p);
            p->prepareToPlay (sr, maxBs);
            juce::AudioBuffer<float> buf (ch, maxBs);
            juce::MidiBuffer midi;
            const int sizes[] = { 1, 7, 32, 64, 333, 512, 1024, 2048 };
            bool finite = true;
            float maxOut = 0.0f, maxOutLimited = 0.0f;
            const int total = (int) sr * 6;
            int done = 0, k = 0;
            auto params = p->getParameters();
            while (done < total)
            {
                const int n = std::min (sizes[k++ % 8], total - done);
                for (int c = 0; c < ch; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        const double t = (double) (done + i) / sr;
                        const float env = (float) (0.5 + 0.5 * std::sin (2 * juce::MathConstants<double>::pi * 0.7 * t));
                        buf.setSample (c, i, env * (noise (rng) + 0.6f * (float) std::sin (2 * juce::MathConstants<double>::pi * 180.0 * t)) * 2.0f);
                    }
                juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), ch, n);
                p->processBlock (view, midi);
                const bool limitedPhase = done > total / 2;
                for (int c = 0; c < ch; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        const float v = view.getSample (c, i);
                        if (! std::isfinite (v)) finite = false;
                        maxOut = std::max (maxOut, std::abs (v));
                        if (limitedPhase && done + i > total / 2 + (int) sr / 10) maxOutLimited = std::max (maxOutLimited, std::abs (v));
                    }
                done += n;

                // first half: random automation of everything except the limiter
                if (! limitedPhase && k % 3 == 0)
                    for (int j = 0; j < 6; ++j)
                    {
                        auto* prm = params[(int) (u01 (rng) * (float) params.size()) % params.size()];
                        if (prm == p->getBypassParameter() || dynamic_cast<juce::HostedAudioProcessorParameter*> (prm) == nullptr
                            || prm == paramById (*p, "lOn") || prm == paramById (*p, "lCeil") || prm == paramById (*p, "lRel")
                            || prm == paramById (*p, "outGain") || prm == paramById (*p, "rQuality"))
                            continue;
                        prm->setValueNotifyingHost (u01 (rng));
                    }
                if (limitedPhase && k % 50 == 0)
                    setNorm (*p, "rQuality", u01 (rng));   // switching resolution while running
            }
            CHECK (finite, "%s @ %.0f Hz: output finite", ch == 1 ? "mono" : "stereo", sr);
            CHECK (maxOutLimited <= 0.70795f * 1.0001f, "%s @ %.0f Hz: limiter ceiling -3 dB respected under automation (max %.4f)", ch == 1 ? "mono" : "stereo", sr, maxOutLimited);
            p->releaseResources();
        }

    // ---------------------------------------------------------------- state
    std::printf ("[State save / restore]\n");
    {
        auto a = load (fm, desc, 48000, 512);
        auto b = load (fm, desc, 48000, 512);
        if (a && b)
        {
            for (auto* prm : a->getParameters())
                if (prm != a->getBypassParameter())
                    prm->setValueNotifyingHost (u01 (rng));
            // let the plugin snap booleans / choices / steps, then compare what it reports
            juce::MemoryBlock mb0;
            a->getStateInformation (mb0);
            a->setStateInformation (mb0.getData(), (int) mb0.getSize());
            juce::MemoryBlock mb;
            a->getStateInformation (mb);
            b->setStateInformation (mb.getData(), (int) mb.getSize());
            CHECK (mb0 == mb, "state is stable across a save/load cycle (%d bytes)", (int) mb.getSize());
            juce::MemoryBlock mbB;
            b->getStateInformation (mbB);
            if (mbB != mb)
                std::printf ("  info: state bytes differ after restore (%d vs %d bytes)\n", (int) mb.getSize(), (int) mbB.getSize());
            auto pa = a->getParameters(), pb = b->getParameters();
            int mismatches = 0;
            for (int i = 0; i < pa.size() && i < pb.size(); ++i)
            {
                if (pa[i] == a->getBypassParameter()) continue;
                const auto ta = pa[i]->getText (pa[i]->getValue(), 32), tb = pb[i]->getText (pb[i]->getValue(), 32);
                if (std::abs (pa[i]->getValue() - pb[i]->getValue()) > 1.0e-4f && ta != tb)
                {
                    if (mismatches < 8)
                        std::printf ("    %s: %s (%f) vs %s (%f)\n", pa[i]->getName (64).toRawUTF8(), ta.toRawUTF8(), pa[i]->getValue(), tb.toRawUTF8(), pb[i]->getValue());
                    ++mismatches;
                }
            }
            CHECK (mismatches == 0, "second instance restored all parameters (%d mismatches)", mismatches);
            CHECK (pa.size() > 120, "parameter count %d", pa.size());
        }
        else ++failures;
    }

    // ---------------------------------------------------------------- editor
    if (gui)
    {
        std::printf ("[Editor]\n");
        auto p = load (fm, desc, 48000, 512);
        if (p)
        {
            setLayout (*p, 2);
            p->prepareToPlay (48000, 512);
            bool ok = true;
            for (int round = 0; round < 3; ++round)
            {
                std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded());
                if (ed == nullptr) { ok = false; break; }
                juce::AudioBuffer<float> buf (2, 512);
                juce::MidiBuffer midi;
                for (int blk = 0; blk < 50; ++blk)
                {
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) buf.setSample (c, i, noise (rng));
                    p->processBlock (buf, midi);
                }
                juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            }
            CHECK (ok, "editor opened and closed 3x while processing");
        }
        else ++failures;
    }

    std::printf ("\n%s (%d failures)\n", failures == 0 ? "HOST TESTS PASSED" : "HOST TESTS FAILED", failures);
    return failures == 0 ? 0 : 1;
}
