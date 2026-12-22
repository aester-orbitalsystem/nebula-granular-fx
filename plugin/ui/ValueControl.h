#pragma once

#include "Parameters.h"
#include "Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace nebula::ui
{

// Everything a knob, a slider and a number box share: dragging, wheel, keys, reset, the host's menu and
// accessibility. Subclasses only draw. A control can have a second parameter that takes over in SYNC.
class ValueControl : public juce::Component
{
public:
    using Format = std::function<juce::String (float)>;

    ValueControl (const juce::String& title, juce::RangedAudioParameter& parameter, Format format = {});
    ~ValueControl() override;

    void setSyncedParameter (juce::RangedAudioParameter& parameter, Format format = {});
    void setSynced (bool shouldUseSyncedParameter);

    juce::RangedAudioParameter& parameter() const { return active().parameter; }
    float proportion() const { return parameter().getValue(); }
    juce::String text() const;

    // Which LFO target this control is. While an LFO moves it, live() is where to, and otherwise it is negative.
    void setModTarget (ModTarget t) { target = t; }
    void showModulation (const Modulation&, const std::array<bool, numModTargets>& moved);
    void showLive (float place);   // the same, worked out elsewhere
    float live() const { return liveValue; }

    // Hovered, focused or being dragged.
    bool isInUse() const;

    std::function<void()> onChange;   // the value, or isInUse(), changed

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { changed(); }
    void mouseExit (const juce::MouseEvent&) override { changed(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { changed(); }
    void focusLost (FocusChangeType) override { changed(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

protected:
    // How far a drag moved the value, for a change in position since the last call.
    virtual float dragged (juce::Point<float> distance) const { return -distance.y / 600.0f; }
    // Where a click puts the value. Negative leaves it alone.
    virtual float clicked (juce::Point<float>) const { return -1.0f; }

private:
    struct Binding
    {
        Binding (ValueControl& owner, juce::RangedAudioParameter& p, Format f)
            : parameter (p), format (std::move (f)), attachment (p, [&owner] (float) { owner.changed(); }) {}

        juce::RangedAudioParameter& parameter;
        Format format;
        juce::ParameterAttachment attachment;
    };

    Binding& active() const { return synced && second != nullptr ? *second : *first; }
    void changed();
    void setProportion (float);        // inside a gesture
    void setInOneStep (float);
    float wholeSteps() const;
    void endDrag();

    std::unique_ptr<Binding> first, second;
    bool synced = false;
    Binding* dragging = nullptr;
    float exact = 0.0f;                // the value before it snaps to a step
    juce::Point<float> last;
    juce::uint32 lastWheel = 0;
    ModTarget target = ModTarget::off;
    float liveValue = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ValueControl)
};

// Opens the host's own menu for a parameter, for automation and MIDI links. Returns false without one.
bool showHostMenu (juce::Component&, juce::RangedAudioParameter&);

} // namespace nebula::ui
