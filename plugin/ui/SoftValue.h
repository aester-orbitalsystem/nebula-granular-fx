#pragma once

#include "ValueControl.h"

namespace nebula::ui
{

// Glides to what it is asked for, with a soft start and a soft end.
class SoftValue
{
public:
    void advance (float wanted, float seconds, float time)
    {
        const float part = started ? 1.0f - std::exp (-seconds / time) : 1.0f;
        started = true;
        first += part * (wanted - first);
        second += part * (first - second);
    }
    bool hasStarted() const { return started; }
    float now() const { return second; }

private:
    float first = 0.0f, second = 0.0f;
    bool started = false;
};

// Where a control is, for a picture. The picture never jumps: it glides after the control. What an LFO adds passes
// almost unchanged, or its movement would be lost.
class SoftControl
{
public:
    static constexpr float usual = 0.085f, slow = 0.17f;   // slow is for those that move a place in the past

    explicit SoftControl (const ValueControl& c, float seconds = usual) : control (c), time (seconds) {}

    void advance (float seconds)
    {
        const float wanted = control.live() >= 0.0f ? control.live() - control.proportion() : 0.0f;
        added = own.hasStarted() ? added + (1.0f - std::exp (-seconds / 0.03f)) * (wanted - added) : wanted;
        own.advance (control.proportion(), seconds, time);
    }
    float now() const { return own.hasStarted() ? juce::jlimit (0.0f, 1.0f, own.now() + added) : control.proportion(); }
    float value() const { return control.parameter().convertFrom0to1 (now()); }

private:
    const ValueControl& control;
    float time, added = 0.0f;
    SoftValue own;
};

} // namespace nebula::ui
