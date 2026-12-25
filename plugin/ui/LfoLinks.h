#pragma once

#include "NebulaProcessor.h"
#include "Theme.h"
#include "ViewFade.h"

namespace nebula::ui
{

using MovedTargets = std::array<bool, numModTargets>;

// How the links between LFOs and controls look, in design pixels. All in one place, to adjust from feedback.
namespace link
{
inline const std::array<juce::Colour, numLfos> colours { juce::Colour { 0xffff94cf }, juce::Colour { 0xff7fb4ff } };
inline juce::Colour colourOf (int lfo) { return colours[static_cast<std::size_t> (lfo)]; }
inline constexpr float arcGap = 3.6f;              // between a ring and the arc outside (LFO 1) or inside (LFO 2)
inline constexpr float arcWidth = 2.4f, arcWidthInUse = 3.2f;
inline constexpr float light = 2.2f, lightOnMain = 2.5f;   // radius of the light on an arc, where the LFO is now
inline constexpr float restOfArc = 0.13f;          // how visible the part that the LFO does not reach is
inline constexpr float dot = 9.0f, dotOnMain = 10.0f;   // radius
inline constexpr float dotDistance = 23.0f;
inline constexpr float lift = 4.0f;                // of a dot in use in ADV, to leave room for the arrows
inline constexpr float arrow = 7.0f, arrowWidth = 1.8f;
inline constexpr float tint = 0.07f, tintUnderMouse = 0.22f;   // of the controls that can take the LFO being carried
inline constexpr float asleep = 0.45f;             // the knobs of an effect that is off
inline constexpr float faded = 0.28f;              // the controls that are not concerned
inline constexpr float dragForAll = 150.0f;        // a drag this long goes from 0 to 100 %
inline constexpr float fine = 0.2f;                // with Shift
inline constexpr float snap = 0.02f;               // so close to 0 is 0
inline constexpr float firstAmount = 0.3f;         // when an LFO is dropped on a control
inline constexpr float room = 6.0f;                // around a ring, for the arc outside
}

juce::String targetName (ModTarget);        // as on its control
juce::String targetOwner (ModTarget);       // its algorithm or its effect, or empty
juce::String fullTargetName (ModTarget);    // with the effect, because several have an AMOUNT
juce::String shownAmount (float amount);    // "+30 %"

// An LFO's numbered dot, and the arrows around it that say which way to drag.
void drawDot (juce::Graphics&, juce::Point<float> centre, int lfo, float radius);
void drawLight (juce::Graphics&, juce::Point<float> centre, int lfo, float radius);   // on its arc, where it is now
void drawArrows (juce::Graphics&, juce::Point<float> centre, int lfo, float radius, float bounce);

// What the LFOs move, and the gesture that is changing it now. One for the window; every control looks at it.
class LfoLinks
{
public:
    struct Link
    {
        int lfo;
        ModTarget target;
        bool operator== (const Link&) const = default;
    };
    struct Carry
    {
        int lfo;
        juce::Point<float> from, now;     // in the window's design pixels
        View startedIn;
    };

    LfoLinks (NebulaProcessor&);

    void refresh();   // from the plugin; call before the controls look
    std::optional<float> amount (Link l) const { return amounts.get (l.lfo, l.target); }
    std::vector<ModTarget> targetsOf (int lfo) const;   // the oldest first, as far as this window knows
    float depth (int lfo) const { return depths[static_cast<std::size_t> (lfo)]; }
    float value (int lfo) const { return values[static_cast<std::size_t> (lfo)]; }   // now, with its depth
    MovedTargets moved() const;
    // Its algorithm is chosen or its effect is on. What an LFO moves in the others waits.
    bool isAwake (ModTarget t) const { return targetOwner (t).isEmpty() || awake.contains (targetOwner (t)); }

    void set (Link, float amount);   // during a gesture
    void finish();                   // at its end
    void drop (Link);
    void remove (Link);

    std::optional<Carry> carry;      // an LFO on its way to a control
    ModTarget under = ModTarget::off;
    int hovered = -1;                // the LFO whose tab the mouse is on
    std::optional<Link> dropped() const;   // for a few seconds, to show how to go on

    void say (const juce::String&, float seconds = 2.5f);
    juce::String note() const;       // what just happened, for the line beside SYNC
    static juce::String hintFor (Link, const char* gesture);

    std::function<void (int)> onChoose;   // an LFO was dropped, so its settings should show
    std::function<void()> onCarry;        // it began, moved or ended
    std::function<void()> onDrop;

private:
    static double now() { return 0.001 * juce::Time::getMillisecondCounterHiRes(); }

    NebulaProcessor& processor;
    LfoAmounts amounts;
    juce::StringArray awake;   // the algorithm in use and the effects that are on
    std::array<float, numLfos> depths {}, values {};
    std::array<std::vector<ModTarget>, numLfos> order;
    std::optional<Link> last;
    double lastUntil = 0.0;
    juce::String said;
    double saidUntil = 0.0;
};

} // namespace nebula::ui
