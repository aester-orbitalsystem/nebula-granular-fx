#include "Sink.h"

namespace nebula::fx
{

namespace
{
constexpr double loopSeconds = 0.34;
constexpr double swingSeconds = 0.044 / 3.0;         // for each semitone. Over half a cycle this sinks by about one.
constexpr double mostSwing = 0.75;                    // of the loop, so it never gets too short
constexpr double mostSpeed = 0.5;                    // the loop is never read slower or faster than this around 1
constexpr double rightLoop = 1.03, rightSwing = 1.15, rightLater = 0.02;   // cycles
constexpr double diffuserSeconds[] { 0.0113, 0.0197, 0.0311 };
constexpr float diffusion = 0.55f;
constexpr double lowestLoopHz = 60.0, highestLoopHz = 9000.0;
constexpr double deepHz = 70.0;                      // the echoes have next to nothing below, so the sound itself keeps all of it
constexpr double jumpSeconds = 0.12;                 // the song jumps, and the echoes blend over to the new place
constexpr double smallestJump = 0.0005;              // seconds. Anything less is only rounding.
constexpr double swingGlide = 0.25;                  // seconds
constexpr double dryShare = 0.45;
constexpr float mostBack = 0.95f;

double roundSeconds (double loopLength)
{
    for (const double seconds : diffuserSeconds)
        loopLength += seconds;
    return loopLength;
}

double wrapped (double cycles) { return cycles - std::floor (cycles); }
}

float Sink::Diffuser::run (std::size_t c, float x)
{
    auto& slot = ring[c][at];
    const float out = slot - diffusion * x;
    slot = x + diffusion * out;
    return out;
}

double Sink::sunk (double semitones)
{
    // At each round the pitch falls by as much as the loop grew meanwhile, so all of them together make this ratio.
    const auto side = [] (double middle, double grown) { return 12.0 * std::log2 ((roundSeconds (middle) + grown) / (roundSeconds (middle) - grown)); };
    const double grown = std::clamp (semitones * swingSeconds, 0.0, mostSwing * loopSeconds);
    return 0.5 * (side (loopSeconds, grown) + side (rightLoop * loopSeconds, rightSwing * grown));
}

double Sink::depthThatSinks (double wanted)
{
    double low = 0.0, high = mostSwing * loopSeconds / swingSeconds;
    for (int i = 0; i < 40; ++i)
        (sunk (0.5 * (low + high)) < wanted ? low : high) = 0.5 * (low + high);
    return high;
}

void Sink::prepare (double sampleRate)
{
    rate = sampleRate;
    std::size_t size = 1;
    while (static_cast<double> (size) < rate * (loopSeconds * (rightLoop + mostSwing * rightSwing)) + 8.0)
        size *= 2;
    for (auto& channel : loop)
        channel.assign (size, 0.0f);
    for (std::size_t i = 0; i < diffusers.size(); ++i)
        for (auto& ring : diffusers[i].ring)
            ring.assign (static_cast<std::size_t> (diffuserSeconds[i] * rate), 0.0f);

    const auto f = [] (double v) { return static_cast<float> (v); };
    const double w = std::tan (std::numbers::pi * lowestLoopHz / rate), n = 1.0 / (1.0 + std::numbers::sqrt2 * w + w * w);
    lows = { f (n), f (-2.0 * n), f (n), f (2.0 * (w * w - 1.0) * n), f ((1.0 - std::numbers::sqrt2 * w + w * w) * n), {}, {} };
    const double d = std::tan (std::numbers::pi * deepHz / rate), m = 1.0 / (1.0 + std::numbers::sqrt2 * d + d * d);
    deep = { f (d * d * m), f (2.0 * d * d * m), f (d * d * m), f (2.0 * (d * d - 1.0) * m), f ((1.0 - std::numbers::sqrt2 * d + d * d) * m), {}, {} };
    const double v = std::tan (std::numbers::pi * highestLoopHz / rate);
    highs = { f (v / (1.0 + v)), f (v / (1.0 + v)), 0.0f, f ((v - 1.0) / (v + 1.0)), 0.0f, {}, {} };

    blend.prepare (std::max (1, static_cast<int> (blendSeconds * rate)));
    jump.prepare (std::max (1, static_cast<int> (jumpSeconds * rate)));
    start ({});
}

void Sink::start (const FxValues::Sink& v)
{
    clear();
    engaged = v.on;
    blend.setTarget (engaged ? 1.0f : 0.0f);
    blend.jumpToTarget();
}

void Sink::clear()
{
    for (auto* filter : { &lows, &highs, &deep })
        filter->first = filter->second = {};
    for (auto& diffuser : diffusers)
    {
        for (auto& ring : diffuser.ring)
            std::fill (ring.begin(), ring.end(), 0.0f);
        diffuser.at = 0;
    }
    at = 0;   // the rings may be shorter than before, at a lower sample rate
    written = 0;
    isNew = true;
    jump.setTarget (1.0f);
    jump.jumpToTarget();
}

Sink::Reach Sink::reachAt (double cycles) const
{
    const auto wave = [] (double x) { return std::cos (2.0 * std::numbers::pi * x); };
    const double middle = loopSeconds * rate;
    return { middle - swing * wave (cycles), rightLoop * middle - rightSwing * swing * wave (cycles - rightLater) };
}

void Sink::advance (const FxValues::Sink& v)
{
    tail = v.seconds;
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

    const double ahead = interval * v.perSample;
    const double most = mostSpeed / (2.0 * std::numbers::pi * rightSwing * std::max (1.0e-12, v.perSample));
    const double wantedSwing = std::min ({ std::max (0.0, static_cast<double> (v.semitones)) * swingSeconds * rate, mostSwing * loopSeconds * rate, most });
    if (isNew)
    {
        swing = wantedSwing;
        place = v.cycle;
        reach = reachAt (place);
    }

    // The song has jumped. The echoes go on as they were and blend over to the new place, so no pitch bends. A jump
    // during a blend waits for its end.
    if (jump.isAt (1.0f))
    {
        const auto here = reachAt (place), there = reachAt (v.cycle);
        if (std::abs (here[0] - there[0]) > smallestJump * rate || std::abs (here[1] - there[1]) > smallestJump * rate)
        {
            oldReach = reach;
            for (std::size_t c = 0; c < 2; ++c)
                oldStep[c] = (reachAt (place + ahead)[c] - reach[c]) / interval;
            reach = there;
            jump.setTarget (0.0f);
            jump.jumpToTarget();
            jump.setTarget (1.0f);
        }
        place = v.cycle;
    }
    place = wrapped (place + ahead);
    swing += (1.0 - std::exp (-interval / (swingGlide * rate))) * (wantedSwing - swing);
    const auto next = reachAt (place);
    for (std::size_t c = 0; c < 2; ++c)
        reachStep[c] = (next[c] - reach[c]) / interval;

    const double round = roundSeconds (loopSeconds);
    const double returned = std::min (static_cast<double> (mostBack), std::pow (10.0, -3.0 * round / std::max (0.01, v.seconds)));
    // All echoes together, for a sound whose echoes are unrelated. So TAIL does not change the level.
    const double level = 1.0 / std::sqrt (dryShare * dryShare + returned * returned / (1.0 - returned * returned));
    const auto move = [this] (float& now, float& step, double target)
    {
        if (isNew)
            now = static_cast<float> (target);
        step = (static_cast<float> (target) - now) / interval;
    };
    move (back, backStep, returned);
    move (dry, dryStep, dryShare * level);
    move (wet, wetStep, returned * level);
    isNew = false;
}

float Sink::read (std::size_t channel, double samples) const
{
    const int whole = static_cast<int> (samples);
    if (written < whole + 2)
        return 0.0f;
    const auto& ring = loop[channel];
    const auto sample = [&] (int further) { return ring[(at - static_cast<std::size_t> (whole + further)) & (ring.size() - 1)]; };
    const float t = static_cast<float> (samples - whole);
    const float p = sample (-1), q = sample (0), r = sample (1), s = sample (2);
    return betweenSamples (p, q, r, s, t);
}

void Sink::process (float* left, float* right, int numSamples)
{
    if (! engaged)
        return;
    float* const sound[] { left, right };
    for (int i = 0; i < numSamples; ++i)
    {
        const float arrived = jump.next(), amount = blend.next();
        back += backStep;
        dry += dryStep;
        wet += wetStep;
        for (std::size_t c = 0; c < 2; ++c)
        {
            float echo = read (c, reach[c]);
            reach[c] += reachStep[c];
            if (arrived < 1.0f)
            {
                const float old = read (c, oldReach[c]);
                echo = old + arrived * (echo - old);
                oldReach[c] += oldStep[c];
            }
            echo = highs.run (c, lows.run (c, echo));
            for (auto& diffuser : diffusers)
                echo = diffuser.run (c, echo);
            const float in = sound[c][i];
            loop[c][at] = amount * in + back * echo;   // new sound does not break in when it is switched on
            sound[c][i] = in + amount * (dry * in + (1.0f - dry) * deep.run (c, in) + wet * echo - in);
        }
        for (auto& diffuser : diffusers)
            diffuser.next();
        at = (at + 1) & (loop[0].size() - 1);
        ++written;
    }
}

} // namespace nebula::fx
