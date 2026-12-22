#include "Aurora.h"

#include "Sift.h"

namespace nebula::fx
{

namespace
{
constexpr int spectrumSize = 2048;               // at 44.1 or 48 kHz
constexpr double middleBelowHz = 110.0, freeAboveHz = 260.0;
constexpr double lowestHeardHz = 60.0;

// Waves along the frequencies. Each travels at its own pace, so the picture never repeats.
struct Wave { double octaves, height, cyclesPerSecond, start; };
constexpr Wave waves[] { { 1.9, 1.0, 0.043, 0.78 }, { 0.83, 0.8, -0.061, 0.30 }, { 0.41, 0.7, 0.034, 0.23 }, { 0.23, 0.5, -0.052, 0.67 } };

// At these two the waves are as wide and as quick as above.
constexpr float usualWidth = 0.65f, usualRate = 0.35f;
constexpr float usualDrive = 1.5f, mostDrive = 4.0f;   // how far the waves push a frequency towards the sides

constexpr double silentEnergy = 1.0e-12;
constexpr double matchSeconds = 1.5;
}

void AuroraLine::shapeSpectrum()
{
    static_assert (std::size (waves) == numWaves);
    shapes.resize (static_cast<std::size_t> (bins));
    for (int i = 0; i < bins; ++i)
    {
        auto& shape = shapes[static_cast<std::size_t> (i)];
        const double octave = std::log2 (std::max (1.0, hzOf (i) / lowestHeardHz));
        for (std::size_t w = 0; w < numWaves; ++w)
        {
            const double angle = 2.0 * std::numbers::pi * octave / waves[w].octaves;
            shape.sines[w] = static_cast<float> (waves[w].height * std::sin (angle));
            shape.cosines[w] = static_cast<float> (waves[w].height * std::cos (angle));
        }
        shape.reach = static_cast<float> (std::clamp ((hzOf (i) - middleBelowHz) / (freeAboveHz - middleBelowHz), 0.0, 1.0));
    }
    add (&AuroraLine::move, 0, bins, 20.0);
}

void AuroraLine::forget()
{
    for (std::size_t w = 0; w < numWaves; ++w)
        places[w] = waves[w].start;
    match.reset();
    gain = 1.0f;
}

void AuroraLine::move (int, int from, int to)
{
    if (from == 0)
    {
        most = std::min (1.0f, width / usualWidth);
        drive = usualDrive + (mostDrive - usualDrive) * std::max (0.0f, (width - usualWidth) / (1.0f - usualWidth));
        const double faster = static_cast<double> (speed) * speed / (usualRate * usualRate);
        for (std::size_t w = 0; w < numWaves; ++w)
        {
            places[w] += waves[w].cyclesPerSecond * faster * hop / rate;
            places[w] -= std::floor (places[w]);
            const double angle = 2.0 * std::numbers::pi * places[w];
            sines[w] = static_cast<float> (std::sin (angle));
            cosines[w] = static_cast<float> (std::cos (angle));
        }
        energyBefore = energyAfter = 0.0;
    }
    for (int i = from; i < to; ++i)
    {
        const auto k = static_cast<std::size_t> (i);
        const auto& shape = shapes[k];
        energyBefore += static_cast<double> (powerOf (k));
        float height = 0.0f;
        for (std::size_t w = 0; w < numWaves; ++w)
            height += shape.sines[w] * cosines[w] + shape.cosines[w] * sines[w];
        // What one side gains, the other one loses.
        const auto moved = 0.5f * most * shape.reach * std::tanh (drive * height) * (left[k] + right[k]);
        left[k] += moved;
        right[k] -= moved;
        energyAfter += static_cast<double> (powerOf (k));
        left[k] *= gain;
        right[k] *= gain;
    }
    if (to == bins)
    {
        silent = energyBefore < silentEnergy;
        gain = match.follow (energyBefore, energyAfter, hop / rate / matchSeconds, 1.0f);   // from the next spectrum on
    }
}

void Aurora::prepare (double sampleRate)
{
    lines.line (0).prepare (sampleRate, spectrumSize * sizeFactor (sampleRate), 8);
    lines.prepare (sampleRate);
}

void Aurora::advance (const FxValues::Aurora& v)
{
    lines.advance (v.on ? 0 : Lines::through, [&v] (AuroraLine& line) { line.set (std::clamp (v.width, 0.0f, 1.0f), std::clamp (v.rate, 0.0f, 1.0f)); });
}

} // namespace nebula::fx
