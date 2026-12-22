#pragma once

#include <algorithm>

namespace nebula::ui
{

// The way from MAIN to ADV and back. The controls of one view go out before those of the other appear.
class ViewFade
{
public:
    static constexpr float seconds = 0.18f;   // quick enough to go almost unnoticed

    void go (bool toAdv) { target = toAdv ? 1.0f : 0.0f; }   // asking again for the same view changes nothing
    void finish() { position = target; }
    void advance (float time)
    {
        const float step = std::max (0.0f, time) / seconds;
        position = std::clamp (target, position - step, position + step);
    }

    bool isMoving() const { return position != target; }
    float main() const { return smooth (1.0f - 2.0f * position); }   // how visible each view is, from 0 to 1
    float adv() const { return smooth (2.0f * position - 1.0f); }
    float over() const { return smooth (position); }   // for something that opens over a view, which stays

private:
    static float smooth (float x)
    {
        x = std::clamp (x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }
    float position = 0.0f, target = 0.0f;
};

} // namespace nebula::ui
