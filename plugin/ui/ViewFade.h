#pragma once

#include <algorithm>

namespace nebula::ui
{

inline constexpr float fadeSeconds = 0.18f;   // quick enough to go almost unnoticed

inline float smoothFade (float x)
{
    x = std::clamp (x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// Something that opens and closes, over a view or in its place.
class ViewFade
{
public:
    void go (bool toOpen) { target = toOpen ? 1.0f : 0.0f; }
    void finish() { position = target; }
    void advance (float time)
    {
        const float step = std::max (0.0f, time) / fadeSeconds;
        position = std::clamp (target, position - step, position + step);
    }

    bool isMoving() const { return position != target; }
    // From 0 to 1. What it takes the place of goes out before it appears.
    float under() const { return smoothFade (1.0f - 2.0f * position); }
    float instead() const { return smoothFade (2.0f * position - 1.0f); }
    float over() const { return smoothFade (position); }   // for something that opens over what stays

private:
    float position = 0.0f, target = 0.0f;
};

enum class View { main, adv, fx };

// From one view to another. The controls of one go out before those of the other appear.
class ViewSwitch
{
public:
    void go (View view) { wanted = view; }   // asking again for the same view changes nothing
    void finish()
    {
        shown = wanted;
        amount = 1.0f;
        levels = shown == View::main ? 0.0f : 1.0f;
    }
    void advance (float time)
    {
        float step = 2.0f * std::max (0.0f, time) / fadeSeconds;
        if (shown != wanted)
        {
            const float out = std::min (step, amount);
            amount -= out;
            step -= out;
            if (wanted == View::main)
                levels = std::min (levels, amount);
            if (amount <= 0.0f)
                shown = wanted;
        }
        if (shown == wanted)
        {
            amount = std::min (1.0f, amount + step);
            if (shown != View::main)
                levels = std::max (levels, amount);
        }
    }

    bool isMoving() const { return shown != wanted || amount < 1.0f; }
    float of (View view) const { return view == shown ? smoothFade (amount) : 0.0f; }   // how visible it is, from 0 to 1
    float besideMain() const { return smoothFade (levels); }   // IN and OUT, which ADV and FX share

private:
    View shown = View::main, wanted = View::main;
    float amount = 1.0f, levels = 0.0f;
};

} // namespace nebula::ui
