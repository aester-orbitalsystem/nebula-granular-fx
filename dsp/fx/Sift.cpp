#include "Sift.h"

#include <bit>

namespace nebula::fx
{

namespace
{
// How far below the loudest frequency the threshold is, in dB, with AMOUNT at 0 and at 1. Above about 11 dB the
// sound falls silent between two notes.
constexpr float openDb = 75.0f, sparseDb = 11.0f;
constexpr float amountCurve = 0.45f;
constexpr double loudestFallSeconds = 1.5;
constexpr double middleHz = 300.0, lowestTiltedHz = 150.0;
constexpr float mostSlope = 10.0f;    // dB an octave with TILT at 1
constexpr float usualTilt = 0.3f;
constexpr float alwaysDb = 8.0f;      // this close to the loudest frequency everything passes, whatever TILT does
constexpr float silentPower = 1.0e-12f;
constexpr float silentDb = -120.0f;

float toDb (float power) { return 10.0f * std::log10 (power + 1.0e-12f); }
}

int sizeFactor (double sampleRate)
{
    return 1 << std::max (0, static_cast<int> (std::lround (std::log2 (sampleRate / 48000.0))));
}

void SiftLine::shapeSpectrum()
{
    octaves.resize (static_cast<std::size_t> (bins));
    power.resize (static_cast<std::size_t> (bins));
    for (int i = 0; i < bins; ++i)
        octaves[static_cast<std::size_t> (i)] = static_cast<float> (std::log2 (std::max (hzOf (i), lowestTiltedHz) / middleHz));
    add (&SiftLine::measure, 0, bins, 10.0);
    add (&SiftLine::cut, 0, bins, 10.0);
}

void SiftLine::forget()
{
    loudest = 0.0f;
    tiltedLoudest = silentDb;
}

void SiftLine::measure (int, int from, int to)
{
    if (from == 0)
    {
        frameAmount = amount;
        frameTilt = tilt;
        frameSlope = mostSlope * tilt;
        peak = 0.0f;
        tiltedPeak = silentDb;
    }
    for (int i = from; i < to; ++i)
    {
        const auto k = static_cast<std::size_t> (i);
        power[k] = powerOf (k);
        peak = std::max (peak, power[k]);
        if (power[k] > silentPower)
            tiltedPeak = std::max (tiltedPeak, toDb (power[k]) - leanAt (i));
    }
    if (to == bins)
    {
        const double falls = static_cast<double> (hop) / rate / loudestFallSeconds;   // in nepers
        loudest = std::max (peak, loudest * static_cast<float> (std::exp (-2.0 * falls)));
        tiltedLoudest = std::max (tiltedPeak, tiltedLoudest - static_cast<float> (20.0 * falls / std::numbers::ln10));
        silent = peak < silentPower;
    }
}

// Up to the TILT it starts with, the threshold follows the loudest frequency. The more it favours the highs beyond
// that, the more it follows the loudest one among them, so the lows give way.
float SiftLine::baseThreshold() const
{
    const float below = openDb + (sparseDb - openDb) * std::pow (frameAmount, amountCurve);
    const float forHighs = std::clamp ((frameTilt - usualTilt) / (1.0f - usualTilt), 0.0f, 1.0f);
    const float reference = toDb (loudest) + forHighs * std::max (0.0f, tiltedLoudest - toDb (loudest));
    return std::min (reference - below, tiltedLoudest - alwaysDb);
}

void SiftLine::cut (int, int from, int to)
{
    if (silent || frameAmount <= 0.0f)
        return;
    const float threshold = baseThreshold();
    for (int i = from; i < to; ++i)
    {
        const auto k = static_cast<std::size_t> (i);
        if (toDb (power[k]) <= threshold + leanAt (i))
            left[k] = right[k] = {};
    }
}

void Sift::prepare (double sampleRate)
{
    for (int i = 0; i < numSizes; ++i)
        lines.line (i).prepare (sampleRate, (smallest << i) * sizeFactor (sampleRate), 4);
    lines.prepare (sampleRate);
}

int Sift::choice (const FxValues::Sift& v)
{
    const int size = std::clamp (v.size, smallest, smallest << (numSizes - 1));
    return v.on ? std::countr_zero (std::bit_floor (static_cast<unsigned> (size / smallest))) : Lines::through;
}

void Sift::advance (const FxValues::Sift& v)
{
    lines.advance (choice (v), [&v] (SiftLine& line) { line.set (v.amount, v.tilt); });
}

} // namespace nebula::fx
