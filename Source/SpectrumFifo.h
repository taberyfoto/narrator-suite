#pragma once

#include <juce_core/juce_core.h>
#include <vector>

namespace ns
{
/** Lock-free single producer / single consumer sample FIFO (mono sum) for the analyzer. */
class SpectrumFifo
{
public:
    SpectrumFifo() : fifo (1 << 15) { buffer.resize (1 << 15); }

    void push (const float* const* ch, int numCh, int n) noexcept
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite (n, s1, n1, s2, n2);
        const float scale = numCh > 1 ? 0.5f : 1.0f;
        auto write = [&] (int start, int len, int offset)
        {
            for (int i = 0; i < len; ++i)
            {
                float v = 0.0f;
                for (int c = 0; c < numCh; ++c) v += ch[c][offset + i];
                buffer[(size_t) (start + i)] = v * scale;
            }
        };
        if (n1 > 0) write (s1, n1, 0);
        if (n2 > 0) write (s2, n2, n1);
        fifo.finishedWrite (n1 + n2);
    }

    /** Reads everything available into dest (keeps only the last dest.size() samples). */
    template <typename Fn>
    void pull (Fn&& consume)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        if (n1 > 0) consume (buffer.data() + s1, n1);
        if (n2 > 0) consume (buffer.data() + s2, n2);
        fifo.finishedRead (n1 + n2);
    }

private:
    juce::AbstractFifo fifo;
    std::vector<float> buffer;
};
} // namespace ns
