#include "Smear.h"

#include "Sift.h"

#include <random>

namespace nebula::fx
{

namespace
{
constexpr int spectrumSize = 4096;               // at 44.1 or 48 kHz. Smaller blurs the lows.
constexpr double quickestRise = 0.03, slowerRise = 0.12;   // seconds
constexpr float mostSide = 0.11f;                // turns: wide, and still sound in mono
constexpr float turn = 2.0f * std::numbers::pi_v<float>;
constexpr double silentEnergy = 1.0e-12;
constexpr double matchSeconds = 1.5;
constexpr float mostGain = 2.0f;
constexpr float pull = 0.1f;                     // of the way, at each spectrum
constexpr float asideAngle = 0.5f;                // of the right, before the two are added, so that opposite channels do not cancel
const std::complex<float> aside = std::polar (1.0f, asideAngle);

float wrapped (float turns) { return turns - std::round (turns); }
}

void SmearLine::shapeSpectrum()
{
    const auto b = static_cast<std::size_t> (bins);
    held.resize (b);
    turns.resize (b);
    firstTurns.resize (b);
    std::minstd_rand random (1);
    const auto draw01 = [&random] { return static_cast<float> (random() - random.min()) / static_cast<float> (random.max() - random.min()); };
    for (auto& t : firstTurns)
    {
        t.phase = draw01();
        t.side = mostSide * (2.0f * draw01() - 1.0f);
    }
    add (&SmearLine::hold, 0, bins, 25.0);
    add (&SmearLine::lockPeaks, 0, bins, 6.0);
    add (&SmearLine::build, 0, bins, 40.0);
}

void SmearLine::forget()
{
    for (std::size_t k = 0; k < held.size(); ++k)
        held[k] = { .phase = firstTurns[k].phase, .step = wrapped (static_cast<float> (k) * static_cast<float> (hop) / static_cast<float> (size)), .side = firstTurns[k].side };
    match.reset();
    gain = 1.0f;
}

void SmearLine::hold (int, int from, int to)
{
    if (from == 0)
    {
        const double seconds = hop / rate;
        frameAmount = amount;
        rise = static_cast<float> (1.0 - std::exp (-seconds / (quickestRise + slowerRise * frameAmount)));
        fall = static_cast<float> (std::pow (10.0, -3.0 * seconds / std::max (0.01, length)));
        direct = std::cos (0.25f * turn * frameAmount);
        wet = std::sin (0.25f * turn * frameAmount);
        energyBefore = energyAfter = energyHeld = 0.0;
    }
    const float turnsPerBin = static_cast<float> (hop) / static_cast<float> (size);
    for (int i = from; i < to; ++i)
    {
        const auto k = static_cast<std::size_t> (i);
        auto& h = held[k];
        const float l = std::sqrt (std::norm (left[k])), r = std::sqrt (std::norm (right[k]));
        const Complex both { left[k].real() + right[k].real() * aside.real() - right[k].imag() * aside.imag(),
                             left[k].imag() + right[k].real() * aside.imag() + right[k].imag() * aside.real() };
        const float now = std::atan2 (both.imag(), both.real()) / turn;
        // A frequency that gets louder than what is held gives it its exact pitch.
        if (std::max (l, r) > h.level())
        {
            const float expected = wrapped (static_cast<float> (i) * turnsPerBin);
            h.step = expected + wrapped (now - h.heard - expected);
        }
        h.heard = now;
        const auto follow = [this] (float& level, float target) { level = target > level ? level + rise * (target - level) : level * fall; };
        follow (h.left, l);
        follow (h.right, r);
        h.phase = wrapped (h.phase + h.step);
        // While the sound goes on, a quarter turn from it, so that the two of them never cancel a held note.
        if (std::max (l, r) > 0.5f * h.level())
        {
            const float apart = wrapped (h.phase - now + 0.5f * asideAngle / turn);
            h.phase = wrapped (h.phase + pull * ((apart < 0.0f ? -0.25f : 0.25f) - apart));
        }
        turns[k] = { h.phase, h.side };
        energyBefore += static_cast<double> (l) * l + static_cast<double> (r) * r;
        energyHeld += static_cast<double> (h.left) * h.left + static_cast<double> (h.right) * h.right;
    }
    if (to == bins)
        silent = energyBefore + energyHeld < silentEnergy;
}

// The frequencies beside a peak belong to the same partial, so they turn with it.
void SmearLine::lockPeaks (int, int from, int to)
{
    if (silent)
        return;
    const auto level = [this] (int i) { return held[static_cast<std::size_t> (i)].level(); };
    for (int i = std::max (2, from); i < std::min (bins - 2, to); ++i)
    {
        const float here = level (i);
        if (! (here > level (i - 1) && here >= level (i + 1) && here > level (i - 2) && here >= level (i + 2)))
            continue;
        const auto& peak = held[static_cast<std::size_t> (i)];
        for (int d : { -2, -1, 1, 2 })
        {
            const auto k = static_cast<std::size_t> (i + d);
            turns[k] = { peak.phase + (d % 2 == 0 ? 0.0f : 0.5f), peak.side };
            held[k].step = peak.step;
        }
    }
}

void SmearLine::build (int, int from, int to)
{
    if (silent)
        return;
    for (int i = from; i < to; ++i)
    {
        const auto k = static_cast<std::size_t> (i);
        const auto& h = held[k];
        left[k] = direct * left[k] + wet * std::polar (h.left, turn * (turns[k].phase - turns[k].side));
        right[k] = direct * right[k] + wet * std::polar (h.right, turn * (turns[k].phase + turns[k].side));
        energyAfter += static_cast<double> (std::norm (left[k])) + static_cast<double> (std::norm (right[k]));
        left[k] *= gain;
        right[k] *= gain;
    }
    if (to == bins)   // from the next spectrum on
        gain = match.follow (energyBefore, energyAfter, hop / rate / matchSeconds, mostGain);
}

void Smear::prepare (double sampleRate)
{
    lines.line (0).prepare (sampleRate, spectrumSize * sizeFactor (sampleRate), 8);
    lines.prepare (sampleRate);
}

void Smear::advance (const FxValues::Smear& v)
{
    length = v.seconds;
    lines.advance (v.on ? 0 : Lines::through, [&v] (SmearLine& line) { line.set (v.amount, v.seconds); });
}

} // namespace nebula::fx
