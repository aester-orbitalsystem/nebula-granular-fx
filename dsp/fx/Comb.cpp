#include "Comb.h"

namespace nebula::fx
{

namespace
{
constexpr double softeningAt44 = 0.03;   // share of each neighbouring sample, at 44.1 kHz
constexpr double glideSeconds = 0.01;
constexpr double matchSeconds = 1.0;
constexpr float mostGain = 4.0f;
constexpr double lowestToothHz = 10.0, shortestPeriod = 3.0;   // samples
constexpr double longestRing = 30.0;
constexpr double slowShareOfHz = 0.25;   // what is below this share of the first tooth would only build up into a rumble
}

void Comb::prepare (double sampleRate)
{
    rate = sampleRate;
    const double faster = rate / 44100.0;
    softening = static_cast<float> (std::min (0.25, softeningAt44 * faster * faster));
    glide = 1.0 - std::exp (-1.0 / (glideSeconds * rate));
    std::size_t size = 1;
    while (static_cast<double> (size) < rate / lowestToothHz + 8.0)
        size *= 2;
    for (auto& channel : string)
        channel.assign (size, 0.0f);
    blend.prepare (std::max (1, static_cast<int> (blendSeconds * rate)));
    start ({});
}

void Comb::start (const FxValues::Comb& v)
{
    clear();
    engaged = v.on;
    blend.setTarget (engaged ? 1.0f : 0.0f);
    blend.jumpToTarget();
}

void Comb::clear()
{
    for (auto& channel : string)
        std::fill (channel.begin(), channel.end(), 0.0f);
    last = {};
    slow = {};
    at = 0;
    period = 0.0;   // takes the first value at once
    energyBefore = energyAfter = 0.0;
    match.reset();
}

void Comb::advance (const FxValues::Comb& v)
{
    ring = v.seconds;
    if (v.on && ! engaged)
    {
        clear();
        engaged = true;
    }
    if (! engaged)
        return;
    blend.setTarget (v.on ? 1.0f : 0.0f);
    if (! v.on && blend.isAt (0.0f))
    {
        engaged = false;
        return;
    }
    const bool first = period == 0.0;
    wantedPeriod = std::max (shortestPeriod, rate / std::max (lowestToothHz, v.hz));
    if (first)
        period = wantedPeriod;
    const double rounds = std::clamp (v.seconds, 0.001, longestRing) * rate / wantedPeriod;
    match.follow (energyBefore, energyAfter, interval / rate / matchSeconds, mostGain);
    const float gain = match.holdBack (energyAfter);
    energyBefore = energyAfter = 0.0;
    const auto move = [first] (float& now, float& step, double target)
    {
        if (first)
            now = static_cast<float> (target);
        step = (static_cast<float> (target) - now) / interval;
    };
    const double amount = std::clamp (static_cast<double> (v.amount), 0.0, 1.0);
    move (feedback, feedbackStep, std::pow (10.0, -3.0 / rounds));
    move (direct, directStep, std::sqrt (1.0 - amount));
    move (wet, wetStep, std::sqrt (amount) * static_cast<double> (gain));
}

void Comb::process (float* left, float* right, int numSamples)
{
    if (! engaged)
        return;
    const std::size_t mask = string[0].size() - 1;
    float* const sound[] { left, right };
    const auto slowGlide = static_cast<float> (1.0 - std::exp (-2.0 * std::numbers::pi * slowShareOfHz / wantedPeriod));
    for (int i = 0; i < numSamples; ++i)
    {
        period += glide * (wantedPeriod - period);
        const auto whole = static_cast<std::size_t> (period);
        const float part = static_cast<float> (period - static_cast<double> (whole));
        feedback += feedbackStep;
        direct += directStep;
        wet += wetStep;
        const float amount = blend.next();
        for (std::size_t c = 0; c < 2; ++c)
        {
            auto& tones = string[c];
            const float round = betweenSamples (tones[(at - whole + 1) & mask], tones[(at - whole) & mask],
                                                tones[(at - whole - 1) & mask], tones[(at - whole - 2) & mask], part);
            const float in = sound[c][i];
            slow[c] += slowGlide * (in - slow[c]);
            const float struck = in - slow[c];
            const float out = amount * struck + feedback * round;   // the string is not struck when it is switched on
            // Softening looks one sample ahead, so it does not change the pitch.
            auto& [one, two] = last[c];
            tones[(at - 1) & mask] = one + softening * (out - 2.0f * one + two);
            two = one;
            one = out;
            energyBefore += static_cast<double> (struck) * struck;
            energyAfter += static_cast<double> (out) * out;
            sound[c][i] = in + amount * (direct * struck + wet * out + slow[c] - in);
        }
        at = (at + 1) & mask;
    }
}

} // namespace nebula::fx
