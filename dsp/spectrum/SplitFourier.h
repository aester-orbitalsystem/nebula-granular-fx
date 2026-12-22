#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <vector>

namespace nebula
{

// A Fourier transform (Stockham, radix 2) that can stop after any part of a pass. One transform handles two
// channels: left as the real part and right as the imaginary part.
class SplitFourier
{
public:
    using Complex = std::complex<float>;

    void prepare (int newSize)
    {
        size = newSize;
        passes = std::countr_zero (static_cast<unsigned> (size));
        const auto n = static_cast<std::size_t> (size);
        for (auto& buffer : buffers)
            buffer.assign (n, {});
        twiddles.resize (n / 2);
        for (std::size_t i = 0; i < n / 2; ++i)
            twiddles[i] = Complex { std::polar (1.0, -2.0 * std::numbers::pi * static_cast<double> (i) / size) };
    }

    int numPasses() const { return passes; }
    // Nanoseconds for one of the size / 2 steps of a pass.
    static double costOf (int pass) { return std::max (1.0, 7.0 / (1 << pass)); }

    std::vector<Complex>& samples() { return buffers[0]; }
    std::vector<Complex>& spectrum() { return buffers[static_cast<std::size_t> (passes & 1)]; }

    // Passes from 0 go to the spectrum. The next numPasses() go back to samples, which come out size times too loud.
    void run (int pass, int from, int to)
    {
        const bool back = pass >= passes;
        const int stride = 1 << (back ? pass - passes : pass);
        const Complex* source = buffers[static_cast<std::size_t> (pass & 1)].data();
        Complex* target = buffers[static_cast<std::size_t> (~pass & 1)].data();
        for (int i = from; i < to;)
        {
            const int base = i & ~(stride - 1);
            const int last = std::min (to, base + stride);
            const float c = twiddles[static_cast<std::size_t> (base)].real();
            const float s = back ? -twiddles[static_cast<std::size_t> (base)].imag() : twiddles[static_cast<std::size_t> (base)].imag();
            for (; i < last; ++i)
            {
                const Complex a = source[i], b = source[i + size / 2];
                const Complex d = a - b;
                target[i + base] = a + b;
                target[i + base + stride] = { d.real() * c - d.imag() * s, d.real() * s + d.imag() * c };
            }
        }
    }

private:
    int size = 0, passes = 0;
    std::array<std::vector<Complex>, 2> buffers;   // the transform goes back and forth between these
    std::vector<Complex> twiddles;
};

} // namespace nebula
