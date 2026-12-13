// ViolinMIDI core - 2.4: a small in-place radix-2 FFT (complex, power-of-two sizes).
// Used by BleedGuard's sum-frequency search. The tables are built in prepare();
// transform() never allocates. Header only, plain C++17.
#pragma once

#include <cmath>
#include <utility>
#include <vector>

namespace vm
{

class Fft
{
public:
    /** n: a power of two, 2 .. 65536. Allocates. */
    void prepare (int n)
    {
        size = 2;
        while (size < n && size < 65536)
            size <<= 1;
        cosTable.resize ((size_t) size / 2);
        sinTable.resize ((size_t) size / 2);
        for (int k = 0; k < size / 2; ++k)
        {
            const double w = 2.0 * 3.14159265358979323846 * (double) k / (double) size;
            cosTable[(size_t) k] = (float) std::cos (w);
            sinTable[(size_t) k] = (float) std::sin (w);
        }
        reversed.resize ((size_t) size);
        int bits = 0;
        while ((1 << bits) < size)
            ++bits;
        for (int i = 0; i < size; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b))
                    r |= 1 << (bits - 1 - b);
            reversed[(size_t) i] = r;
        }
    }

    int length() const noexcept { return size; }

    /** Forward transform of `size` complex values (re, im), in place. */
    void transform (float* re, float* im) const noexcept
    {
        if (reversed.empty())
            return;
        for (int i = 0; i < size; ++i)
        {
            const int j = reversed[(size_t) i];
            if (j > i)
            {
                std::swap (re[i], re[j]);
                std::swap (im[i], im[j]);
            }
        }
        for (int len = 2; len <= size; len <<= 1)
        {
            const int half = len / 2, step = size / len;
            for (int i = 0; i < size; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const float wr = cosTable[(size_t) (k * step)], wi = -sinTable[(size_t) (k * step)];
                    const int a = i + k, b = a + half;
                    const float tr = re[b] * wr - im[b] * wi;
                    const float ti = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - tr;
                    im[b] = im[a] - ti;
                    re[a] += tr;
                    im[a] += ti;
                }
        }
    }

private:
    int size = 0;
    std::vector<float> cosTable, sinTable;
    std::vector<int> reversed;
};

} // namespace vm
