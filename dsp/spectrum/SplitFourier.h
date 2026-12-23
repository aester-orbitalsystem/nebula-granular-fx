#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <complex>
#include <cstddef>
#include <numbers>
#include <type_traits>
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
        const float direction = back ? -1.0f : 1.0f;
        const auto count = [] (int n) { return static_cast<std::size_t> (n); };
        if (stride == 1)
        {
            each (floats (source + from), floats (source + from + size / 2), floats (target + 2 * from), floats (&twiddles[count (from)]), direction, count (to - from));
            return;
        }
        for (int i = from; i < to;)
        {
            const int base = i & ~(stride - 1), last = std::min (to, base + stride);
            const auto turn = twiddles[count (base)];
            const auto steps = [&] (auto n) { alike (floats (source + i), floats (source + i + size / 2), floats (target + i + base), floats (target + i + base + stride), turn.real(), direction * turn.imag(), n); };
            // For the short ones, a compiler does better when it knows how many there are.
            switch (last - i)
            {
                case 2: steps (std::integral_constant<std::size_t, 2> {}); break;
                case 4: steps (std::integral_constant<std::size_t, 4> {}); break;
                case 8: steps (std::integral_constant<std::size_t, 8> {}); break;
                default: steps (count (last - i));
            }
            i = last;
        }
    }

private:
    // The standard lets an array of complex numbers be read as floats. The loops below are written with them, and with
    // the promise that nothing overlaps, so that compilers use vector instructions.
    static const float* floats (const Complex* c) { return reinterpret_cast<const float*> (c); }
    static float* floats (Complex* c) { return reinterpret_cast<float*> (c); }

    // Steps that share one twiddle.
    template <typename Count>
    static void alike (const float* __restrict a, const float* __restrict b, float* __restrict sum, float* __restrict turned, float c, float s, Count n)
    {
        for (std::size_t i = 0; i < 2 * n; i += 2)
        {
            const float real = a[i] - b[i], imaginary = a[i + 1] - b[i + 1];
            sum[i] = a[i] + b[i];
            sum[i + 1] = a[i + 1] + b[i + 1];
            turned[i] = real * c - imaginary * s;
            turned[i + 1] = real * s + imaginary * c;
        }
    }

    // Steps that each have their own.
    static void each (const float* __restrict a, const float* __restrict b, float* __restrict out, const float* __restrict turns, float direction, std::size_t n)
    {
        for (std::size_t i = 0; i < n; ++i)
        {
            const float c = turns[2 * i], s = direction * turns[2 * i + 1];
            const float real = a[2 * i] - b[2 * i], imaginary = a[2 * i + 1] - b[2 * i + 1];
            out[4 * i] = a[2 * i] + b[2 * i];
            out[4 * i + 1] = a[2 * i + 1] + b[2 * i + 1];
            out[4 * i + 2] = real * c - imaginary * s;
            out[4 * i + 3] = real * s + imaginary * c;
        }
    }

    int size = 0, passes = 0;
    std::array<std::vector<Complex>, 2> buffers;   // the transform goes back and forth between these
    std::vector<Complex> twiddles;
};

} // namespace nebula
