// Narrator Suite - small self-contained radix-2 FFT (no allocations after prepare)
#pragma once

#include <vector>
#include <complex>
#include <cmath>
#include <cstddef>

namespace ns
{
class FFT
{
public:
    using cpx = std::complex<float>;

    void prepare (int newOrder)
    {
        order = newOrder;
        size = 1 << order;
        twiddle.resize ((size_t) size / 2);
        for (int i = 0; i < size / 2; ++i)
        {
            const double a = -2.0 * 3.14159265358979323846 * i / size;
            twiddle[(size_t) i] = cpx ((float) std::cos (a), (float) std::sin (a));
        }
        bitrev.resize ((size_t) size);
        for (int i = 0; i < size; ++i)
        {
            int r = 0;
            for (int b = 0; b < order; ++b)
                if (i & (1 << b))
                    r |= 1 << (order - 1 - b);
            bitrev[(size_t) i] = r;
        }
    }

    int getSize() const noexcept { return size; }

    /** In-place complex FFT. inverse = true computes the unscaled inverse transform. */
    void perform (cpx* data, bool inverse) const noexcept
    {
        for (int i = 0; i < size; ++i)
        {
            const int j = bitrev[(size_t) i];
            if (j > i)
                std::swap (data[i], data[j]);
        }

        for (int len = 2; len <= size; len <<= 1)
        {
            const int half = len >> 1;
            const int step = size / len;
            for (int i = 0; i < size; i += len)
            {
                for (int k = 0; k < half; ++k)
                {
                    cpx w = twiddle[(size_t) (k * step)];
                    if (inverse)
                        w = std::conj (w);
                    const cpx u = data[i + k];
                    const cpx v = data[i + k + half] * w;
                    data[i + k] = u + v;
                    data[i + k + half] = u - v;
                }
            }
        }
    }

private:
    int order = 0, size = 0;
    std::vector<cpx> twiddle;
    std::vector<int> bitrev;
};
} // namespace ns
