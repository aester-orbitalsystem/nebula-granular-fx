#include "ValueControl.h"

#include "Hints.h"

namespace nebula::ui
{

namespace
{
constexpr float keyStep = 0.02f;
constexpr float fineRatio = 200.0f / 900.0f;   // with Shift
constexpr float wheelRatio = 0.065f;         // a notch of a usual wheel is 0.23, so it moves 1.5 %
constexpr float wheelStepRatio = 3.2f;        // for a few whole steps: a notch moves one
constexpr juce::uint32 wheelPauseMs = 600;

class AccessibleValue final : public juce::AccessibilityValueInterface
{
public:
    explicit AccessibleValue (ValueControl& c) : control (c) {}

    bool isReadOnly() const override { return false; }
    double getCurrentValue() const override { return control.proportion(); }
    juce::String getCurrentValueAsString() const override { return control.text(); }
    void setValue (double value) override { set (static_cast<float> (value)); }
    void setValueAsString (const juce::String& value) override { set (control.parameter().getValueForText (value)); }
    AccessibleValueRange getRange() const override { return { { 0.0, 1.0 }, 0.01 }; }

private:
    void set (float value)
    {
        auto& p = control.parameter();
        p.beginChangeGesture();
        p.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, value));
        p.endChangeGesture();
    }

    ValueControl& control;
};
}

bool showHostMenu (juce::Component& component, juce::RangedAudioParameter& parameter)
{
    auto* editor = component.findParentComponentOfClass<juce::AudioProcessorEditor>();
    auto* host = editor != nullptr ? editor->getHostContext() : nullptr;
    const auto menu = host != nullptr ? host->getContextMenuForParameter (&parameter) : nullptr;
    if (menu == nullptr)
        return false;
    menu->showNativeMenu (editor->getMouseXYRelative());
    return true;
}

ValueControl::ValueControl (const juce::String& title, juce::RangedAudioParameter& p, Format format)
    : first (std::make_unique<Binding> (*this, p, std::move (format)))
{
    setTitle (title);
    setComponentID (p.getParameterID());
    setHelpText (hintFor (p.getParameterID()));
    setWantsKeyboardFocus (true);
    // A click must not take the keyboard away from the host, where Space means play.
    setMouseClickGrabsKeyboardFocus (false);
    setRepaintsOnMouseActivity (true);
}

ValueControl::~ValueControl() { endDrag(); }

void ValueControl::setSyncedParameter (juce::RangedAudioParameter& p, Format format)
{
    second = std::make_unique<Binding> (*this, p, std::move (format));
}

void ValueControl::setSynced (bool shouldUse)
{
    if (synced == shouldUse)
        return;
    endDrag();
    synced = shouldUse;
    changed();
}

juce::String ValueControl::text() const
{
    const auto& binding = active();
    if (binding.format == nullptr)
        return binding.parameter.getCurrentValueAsText();
    return binding.format (binding.parameter.convertFrom0to1 (binding.parameter.getValue()));
}

void ValueControl::showModulation (const Modulation& modulation, const std::array<bool, numModTargets>& moved)
{
    const bool isMoved = target != ModTarget::off && moved[static_cast<std::size_t> (target)];
    showLive (isMoved ? movedByLfos (parameter(), target, synced && second != nullptr, modulation) : -1.0f);
}

void ValueControl::showLive (float now)
{
    if (std::abs (now - liveValue) < 0.001f)
        return;
    liveValue = now;
    repaint();
}

bool ValueControl::isInUse() const
{
    return dragging != nullptr || isMouseOver() || hasKeyboardFocus (false);
}

void ValueControl::changed()
{
    repaint();
    if (auto* handler = getAccessibilityHandler())
        handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
    if (onChange != nullptr)
        onChange();
}

void ValueControl::setProportion (float value)
{
    exact = juce::jlimit (0.0f, 1.0f, value);
    dragging->attachment.setValueAsPartOfGesture (dragging->parameter.convertFrom0to1 (exact));
}

void ValueControl::setInOneStep (float value)
{
    exact = juce::jlimit (0.0f, 1.0f, value);
    active().attachment.setValueAsCompleteGesture (parameter().convertFrom0to1 (exact));
}

void ValueControl::endDrag()
{
    if (dragging != nullptr)
        std::exchange (dragging, nullptr)->attachment.endGesture();
}

void ValueControl::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        showHostMenu (*this, parameter());
        return;
    }
    dragging = &active();
    dragging->attachment.beginGesture();
    exact = proportion();
    last = e.position;
    if (const float place = clicked (e.position); place >= 0.0f && ! e.mods.isShiftDown())
        setProportion (place);
    changed();
}

void ValueControl::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging == nullptr)
        return;
    const float ratio = e.mods.isShiftDown() ? fineRatio : 1.0f;
    setProportion (exact + ratio * dragged (e.position - last));
    last = e.position;
}

void ValueControl::mouseUp (const juce::MouseEvent&)
{
    endDrag();
    changed();
}

void ValueControl::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    endDrag();   // the second click also began a drag
    setInOneStep (parameter().getDefaultValue());
}

float ValueControl::wholeSteps() const
{
    const auto& range = parameter().getNormalisableRange();
    return range.interval > 0.0f ? range.getRange().getLength() / range.interval : 1.0e6f;
}

void ValueControl::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (dragging != nullptr)
        return;
    // Small movements add up until they reach the next step.
    const auto now = juce::Time::getMillisecondCounter();
    if (now - lastWheel > wheelPauseMs)
        exact = proportion();
    lastWheel = now;
    const float steps = wholeSteps();
    const float ratio = juce::jmax (wheelRatio, steps < 50.0f ? wheelStepRatio / steps : 0.0f);
    const float delta = (wheel.isReversed ? -1.0f : 1.0f) * (std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? -wheel.deltaX : wheel.deltaY);
    setInOneStep (exact + delta * ratio * (e.mods.isShiftDown() ? fineRatio : 1.0f));
}

bool ValueControl::keyPressed (const juce::KeyPress& key)
{
    const int code = key.getKeyCode();
    const float direction = code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey    ? 1.0f
                            : code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey ? -1.0f
                                                                                                 : 0.0f;
    if (direction == 0.0f)
        return false;
    // Whole semitones and notes move one at a time.
    const float steps = wholeSteps();
    setInOneStep (proportion() + direction * juce::jmax (keyStep, steps < 50.0f ? 1.0f / steps : 0.0f));
    return true;
}

std::unique_ptr<juce::AccessibilityHandler> ValueControl::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider, juce::AccessibilityActions {},
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<AccessibleValue> (*this) });
}

} // namespace nebula::ui
