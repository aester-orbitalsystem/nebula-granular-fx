#pragma once

#include "LfoLinks.h"
#include "Menu.h"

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
    void setResetValue (float proportion) { resetTo = proportion; }   // for a double-click, instead of the parameter's default

    juce::RangedAudioParameter& parameter() const { return active().parameter; }
    float proportion() const { return parameter().getValue(); }
    juce::String text() const;

    // Which LFO target this control is. While an LFO moves it, live() is where to, and otherwise it is negative.
    void setModTarget (ModTarget t) { target = t; }
    void showModulation (const Modulation&, const std::array<bool, numModTargets>& moved);
    void showLive (float place);   // the same, worked out elsewhere
    float live() const { return liveValue; }

    void setLinks (LfoLinks&);   // the window does this for every control
    void showLinks();            // redraws if an LFO's link to this control, or the gesture on it, changed
    void setAsleep (bool);       // dimmed, because what it sets is off. It still moves.
    // Another control adds to this one: how far that goes, as a place on this one, and the hint that says so. Below zero,
    // nothing is added.
    void showAdded (float place, const juce::String& hint);
    ModTarget modTarget() const { return target; }
    float added() const { return addedTo; }
    bool isOnLink() const { return hovered.has_value(); }   // the mouse is on a dot or an arc of an LFO

    // Hovered, focused, being dragged or typed.
    bool isInUse() const;

    virtual juce::Rectangle<float> numberArea() const { return {}; }   // where the value is written. A click there lets it be typed.
    bool isTyping() const;
    bool isTypedIn (const juce::Component& c) const { return field.get() == &c || (field != nullptr && field->isParentOf (&c)); }
    void stopTyping();   // and keeps the value

    std::function<void()> onChange;   // the value, or isInUse(), changed

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { changed(); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { changed(); }
    void focusLost (FocusChangeType) override { changed(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

protected:
    // Writes the value in numberArea(), or draws the field's box there while it is typed.
    void drawNumber (juce::Graphics&, const juce::Font&, juce::Justification = juce::Justification::centred);

    // How far a drag moved the value, for a change in position since the last call.
    virtual float dragged (juce::Point<float> distance) const { return -distance.y / 600.0f; }
    // Where a click puts the value. Negative leaves it alone.
    virtual float clicked (juce::Point<float>) const { return -1.0f; }

    // A place to take hold of an LFO's link: its dot, or the arc that shows how far it reaches.
    struct Grip
    {
        int lfo;
        bool isArc;
        bool operator== (const Grip&) const = default;
    };
    virtual std::optional<Grip> gripAt (juce::Point<float>) const { return {}; }
    virtual float placeAt (juce::Point<float>) const { return 0.0f; }   // along the control's travel, for an arc

    struct Reach { int lfo; float amount, from, to, now; };   // the last three are places on the control
    std::vector<Reach> reaches (bool withCarried) const;   // LFO 1 first
    int numLinks() const;
    std::optional<int> lfoInUse() const;   // the one whose amount is shown instead of the value
    float bounce() const;                  // of the arrows, just after a drop
    juce::Colour carriedTint() const;      // transparent unless this control can take the LFO being carried

private:
    float placeWith (float shift) const;   // by an LFO
    std::pair<float, float> reach (int lfo, float amount) const;
    struct Look
    {
        std::array<std::optional<float>, numLfos> amounts;
        std::array<float, numLfos> depths {}, values {};
        int carried = -1, inUse = -1;
        bool isUnder = false, isAsleep = false;
        float visible = 1.0f;
        bool operator== (const Look&) const = default;
    };
    struct LinkDrag
    {
        Grip grip;
        float exact, offset, place;   // the amount before it snaps; from the mouse to the end of the arc; where the mouse is, slowed by Shift
        bool started = false;
    };

    class Field final : public juce::TextEditor
    {
    public:
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        std::function<void()> onSecondClick;   // of a double-click that began on the number
        bool isNew = true;
    };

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
    void setHovered (std::optional<Grip>);
    juce::String restingHint() const;
    void dragLink (const juce::MouseEvent&);
    void showMenu();
    void setInOneStep (float);
    float wholeSteps() const;
    void endDrag();
    void reset();
    void startTyping (bool withKeys);
    void takeTyped();

    std::unique_ptr<Binding> first, second;
    bool synced = false;
    Binding* dragging = nullptr;
    float exact = 0.0f;                // the value before it snaps to a step
    juce::Point<float> last;
    juce::uint32 lastWheel = 0;
    ModTarget target = ModTarget::off;
    float liveValue = -1.0f;
    float resetTo = -1.0f;
    float addedTo = -1.0f;
    juce::String addedHint;
    LfoLinks* links = nullptr;
    bool asleep = false;
    Look look;
    std::optional<Grip> hovered;
    std::optional<LinkDrag> linkDrag;
    std::unique_ptr<Field> field;      // made for the first value typed here, then kept
    bool pressedNumber = false;        // the mouse is down on the number and has not moved yet
    bool overNumber = false;
    juce::String textBefore;           // what the field opened with
    bool typedWithKeys = false;        // opened from the keyboard, which then comes back to the control
    std::optional<Grip> press, pressBefore;   // where the last two clicks were, because a double-click needs both on one thing

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ValueControl)
};

// Opens the host's own menu for a parameter, for automation and MIDI links. Returns false without one.
bool showHostMenu (juce::Component&, juce::RangedAudioParameter&);

} // namespace nebula::ui
