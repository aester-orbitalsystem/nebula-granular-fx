#include "SteadyLines.h"

#include <algorithm>
#include <numbers>

namespace nebula::fx
{

namespace
{
constexpr std::size_t slowRing = 4096, mostLines = 160;
constexpr double lowestHz = 24.0;
}

void SteadyLines::prepare (double sampleRate, int shortSize, int hop)
{
    factor = 4 * shortSize / longSize;
    slowRate = sampleRate / factor;
    hopSeconds = hop / sampleRate;
    const int half = halfTaps * factor - 1;
    taps.resize (static_cast<std::size_t> (2 * half + 1));
    double sum = 0.0;
    for (int i = -half; i <= half; ++i)
    {
        const double x = std::numbers::pi * i / factor, turn = std::numbers::pi * i / (half + 1.0);   // cuts at half the slower rate
        const double tap = (i == 0 ? 1.0 : std::sin (x) / x) * (0.42 + 0.5 * std::cos (turn) + 0.08 * std::cos (2.0 * turn));
        taps[static_cast<std::size_t> (i + half)] = static_cast<float> (tap);
        sum += tap;
    }
    for (auto& tap : taps)
        tap /= static_cast<float> (sum);
    for (int band = 0; band < 2; ++band)
    {
        const auto b = static_cast<std::size_t> (band);
        fouriers[b].prepare (sizeOf (band));
        spectra[b].resize (static_cast<std::size_t> (before + 1));
        windows[b].resize (static_cast<std::size_t> (sizeOf (band)));
        for (std::size_t i = 0; i < windows[b].size(); ++i)
            windows[b][i] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (i) / sizeOf (band)));
    }
    slow.resize (slowRing);
    lines.reserve (mostLines);
    forget();
}

void SteadyLines::forget()
{
    std::fill (slow.begin(), slow.end(), Complex {});
    for (auto& band : spectra)
        for (auto& s : band)
            s = {};
    lines.clear();
    newest = 0;
}

// The slower sample j is the sound around j * factor.
void SteadyLines::hear (const std::array<std::vector<float>, 2>& ring, std::int64_t time)
{
    const auto mask = ring[0].size() - 1;
    const int half = halfTaps * factor - 1;
    const auto middle = time - halfTaps * factor;
    auto at = static_cast<std::size_t> (middle - half) & mask;
    float left = 0.0f, right = 0.0f;
    for (std::size_t done = 0; done < taps.size();)   // in one piece, or two where the ring ends
    {
        const auto n = std::min (taps.size() - done, ring[0].size() - at);
        for (std::size_t i = 0; i < n; ++i)
        {
            left += taps[done + i] * ring[0][at + i];
            right += taps[done + i] * ring[1][at + i];
        }
        done += n;
        at = 0;
    }
    slow[static_cast<std::size_t> (middle / factor) & (slowRing - 1)] = { left, right };
}

void SteadyLines::take (int band, std::int64_t middle)
{
    const auto b = static_cast<std::size_t> (band);
    const auto n = windows[b].size();
    const auto first = static_cast<std::size_t> (middle / factor) - n / 2;
    for (std::size_t i = 0; i < n; ++i)
        fouriers[b].samples()[(i + n / 2) & (n - 1)] = windows[b][i] * slow[(first + i) & (slowRing - 1)];
}

void SteadyLines::find (float least)
{
    lines.clear();
    newest = (newest + 1) % spectra[0].size();
    const auto old = (newest + 1) % spectra[0].size();
    for (int band = 0; band < 2; ++band)
    {
        const auto b = static_cast<std::size_t> (band);
        const int n = sizeOf (band);
        const auto& whole = fouriers[b].spectrum();
        auto& now = spectra[b][newest];
        const auto& then = spectra[b][old];
        const float half = 2.0f / static_cast<float> (n);
        for (std::size_t k = 0; k < static_cast<std::size_t> (bins); ++k)
        {
            const auto one = whole[k], other = std::conj (whole[(static_cast<std::size_t> (n) - k) & static_cast<std::size_t> (n - 1)]);
            const auto d = half * (one - other);
            now.left[k] = half * (one + other);
            now.right[k] = { d.imag(), -d.real() };
        }
        const auto power = [&now] (std::size_t k) { return 0.5f * (std::norm (now.left[k]) + std::norm (now.right[k])); };
        const double lowest = band == 0 ? lowestHz : static_cast<double> (splitHz), highest = static_cast<double> (band == 0 ? splitHz : highestHz);
        const auto from = static_cast<std::size_t> (std::max (3.0, lowest * n / slowRate - 2.0)), to = std::min (static_cast<std::size_t> (highest * n / slowRate + 3.0), static_cast<std::size_t> (bins - 2));
        for (auto k = from; k < to && lines.size() < mostLines; ++k)
        {
            const float here = power (k);
            if (! (here > least && here > power (k - 1) && here >= power (k + 1) && here > power (k - 2) && here >= power (k + 2)))
                continue;
            const float x = std::log (power (k - 1) + 1.0e-20f), y = std::log (here), z = std::log (power (k + 1) + 1.0e-20f);
            const double off = 0.5 * static_cast<double> (x - z) / static_cast<double> (x - 2.0f * y + z), hz = (static_cast<double> (k) + off) * slowRate / n;
            if (hz < lowest || hz >= highest)
                continue;
            const double turn = std::numbers::pi * off;
            const auto up = static_cast<float> (std::abs (off) < 1.0e-4 ? 1.0 : turn * (1.0 - off * off) / std::sin (turn));   // from the bin to the peak
            const Complex on { std::polar (1.0, 2.0 * std::numbers::pi * std::fmod (hz * hopSeconds * before, 1.0)) };        // a steady one has turned by this
            const float both = std::norm (now.left[k] + on * then.left[k]) + std::norm (now.right[k] + on * then.right[k]);
            const float apart = std::sqrt (2.0f * here) + std::sqrt (std::norm (then.left[k]) + std::norm (then.right[k]));
            lines.push_back ({ static_cast<float> (hz), here, up * now.left[k], up * now.right[k], std::sqrt (both) / apart });
        }
    }
}

} // namespace nebula::fx
