#include "Spiral.h"

namespace nebula::fx
{

namespace
{
constexpr double lowestDipHz = 90.0;
constexpr double dipDb = -34.0, peakDb = 11.0;
constexpr double dipWidth = 1.6, peakWidth = 3.2;       // Q
constexpr double rightAhead = 0.12;                     // octaves
constexpr double highestShare = 0.43;                   // of the sample rate
constexpr double usualAmount = 0.65;                    // where the dips and peaks are as above
constexpr double catchUpSeconds = 0.05;
constexpr double matchSeconds = 1.5;
constexpr float mostGain = 40.0f;                       // the dips take much away

double nearest (double octaves) { return octaves - std::round (octaves); }
}

void Spiral::prepare (double sampleRate)
{
    rate = sampleRate;
    catchUp = std::exp (-step / (catchUpSeconds * rate));
    blend.prepare (std::max (1, static_cast<int> (blendSeconds * rate)));
    start ({});
}

void Spiral::start (const FxValues::Spiral& v)
{
    clear();
    engaged = v.on;
    blend.setTarget (engaged ? 1.0f : 0.0f);
    blend.jumpToTarget();
}

void Spiral::clear()
{
    bells = {};
    isFirst = true;
    isShaped = false;
    untilShape = 0;
    behind = 0.0;
    gain = 1.0f;
    gainStep = 0.0f;
    energyBefore = energyAfter = heard = 0.0;
    match.reset();
}

void Spiral::advance (const FxValues::Spiral& v)
{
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
    wantedDepth = std::clamp (v.amount, 0.0f, 1.0f);
    perSample = v.perSample;
    if (isFirst)
    {
        isFirst = false;
        place = v.place;
        depth = wantedDepth;
    }
    else
    {
        // The dips are an octave apart, so only the place within the octave counts. After a jump they glide there.
        const double off = nearest (v.place - place);
        place += off;
        behind = nearest (behind - off);
        place = std::fmod (place, numDips);
    }
    // At first the level is the mean of all that was heard, so it settles at once.
    if (energyBefore > 0.0)
        heard += interval / rate;
    match.follow (energyBefore, energyAfter, interval / rate / std::clamp (heard, interval / rate, matchSeconds), mostGain);
    gainStep = (match.holdBack (energyAfter, energyBefore) - gain) / interval;
    energyBefore = energyAfter = 0.0;
}

// Where the bells are at the end of this step.
void Spiral::shape (bool atOnce)
{
    depth += static_cast<float> (1.0 - catchUp) * (wantedDepth - depth);
    behind *= catchUp;
    const double amount = depth / usualAmount;
    const double dips = dipDb * std::sqrt (amount), peaks = peakDb * std::pow (amount, 0.6);
    for (int i = 0; i < numBells; ++i)
    {
        const bool isDip = i % 2 == 0;
        Bell::Shape next;
        for (std::size_t c = 0; c < 2; ++c)
        {
            const double octave = 0.5 * i + place + (atOnce ? 0.0 : step * perSample) + behind + (c == 1 ? rightAhead : 0.0);
            const double share = octave / numDips - std::floor (octave / numDips);
            const double near = std::sin (std::numbers::pi * share);   // 0 at both ends
            const double level = std::pow (10.0, (isDip ? dips * near : peaks * near * near) / 40.0);
            const double g = std::tan (std::numbers::pi * std::min (lowestDipHz * std::exp2 (share * numDips) / rate, highestShare));
            const double damping = 1.0 / ((isDip ? dipWidth : peakWidth) * level);
            const double a1 = 1.0 / (1.0 + g * (g + damping));
            next.a1[c] = static_cast<float> (a1);
            next.a2[c] = static_cast<float> (g * a1);
            next.a3[c] = static_cast<float> (g * g * a1);
            next.lift[c] = static_cast<float> (damping * (level * level - 1.0));
        }
        bells[static_cast<std::size_t> (i)].aim (next, atOnce);
    }
}

void Spiral::process (float* left, float* right, int numSamples)
{
    if (! engaged)
        return;
    for (int i = 0; i < numSamples; ++i)
    {
        if (untilShape == 0)
        {
            if (! isShaped)
                shape (true);
            isShaped = true;
            shape (false);
            untilShape = step;
        }
        --untilShape;
        place += perSample;
        gain += gainStep;
        const float amount = blend.next();
        const Bell::Both in { left[i], right[i] };
        auto out = in;
        for (auto& bell : bells)
            bell.run (out);
        energyBefore += static_cast<double> (in[0] * in[0] + in[1] * in[1]);
        energyAfter += static_cast<double> (out[0] * out[0] + out[1] * out[1]);
        left[i] = in[0] + amount * (gain * out[0] - in[0]);
        right[i] = in[1] + amount * (gain * out[1] - in[1]);
    }
}

} // namespace nebula::fx
