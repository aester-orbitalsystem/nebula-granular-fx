#pragma once

namespace nebula
{

// Moves to a new value over a fixed number of samples, and lands on it exactly.
class LinearRamp
{
public:
    void prepare (int samples) { rampLength = samples; }

    void setTarget (float value)
    {
        if (value == target) return;
        target = value;
        remaining = rampLength;
        step = (target - current) / static_cast<float> (rampLength);
    }

    void jumpToTarget()
    {
        current = target;
        remaining = 0;
    }

    bool isAt (float value) const { return remaining == 0 && current == value; }

    float next()
    {
        if (remaining > 0)
            current = --remaining == 0 ? target : current + step;
        return current;
    }

private:
    float current = 0.0f;
    float target = 0.0f;
    float step = 0.0f;
    int rampLength = 1;
    int remaining = 0;
};

} // namespace nebula
