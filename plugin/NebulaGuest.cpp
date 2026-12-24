// For a while, the window shows the controls of a second Nebula that plays by itself. The first one's controls only step
// aside: none of its settings is ever touched.
#include "Interlude.h"
#include "NebulaEditor.h"

namespace nebula::ui
{

namespace
{
constexpr double afterBars (int n) { return n * 12.0 / 7.0 - 0.05; }
constexpr double advAt = afterBars (2), fxAt = afterBars (8), lfosAt = afterBars (12), sinkAt = afterBars (14);
}

struct NebulaEditor::Guest
{
    // Over everything, so that no click reaches a control. Only PANIC is left free.
    struct Guard final : juce::Component
    {
        explicit Guard (Guest& g) : guest (g) { setTitle ("Nebula"); }
        bool hitTest (int x, int y) override { return ! guest.window.corners.panic.getScreenBounds().contains (localPointToGlobal (juce::Point { x, y })); }
        void mouseDown (const juce::MouseEvent& e) override { guest.touched (e); }
        void mouseDrag (const juce::MouseEvent& e) override { guest.pull = 0.12f * std::tanh (static_cast<float> (-e.getDistanceFromDragStartY()) / 90.0f); }
        void mouseUp (const juce::MouseEvent&) override { guest.release(); }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails&) override
        {
            guest.touched (e);
            guest.release();
        }
        void paint (juce::Graphics& g) override { guest.paintWords (g); }
        Guest& guest;
    };

    Guest (NebulaEditor& o, Interlude& i) : owner (o), interlude (i), window (i.plugin(), juce::File {}, &o.nebula)
    {
        Preset name;
        name.name = "Look at me";
        name.artist = "ORBITAL SYSTEM";
        i.plugin().setPreset (name);
        window.corners.panic.onClick = [this]
        {
            owner.processor.panic();
            interlude.letGo (0.03f);
        };
        window.corners.panic.setHelpText ({});
        window.setSize (o.getWidth(), o.getHeight());
        window.showPreset();
        window.applyFade();
    }

    // It takes the window over while the gas falls in and the controls are out of sight.
    void begin()
    {
        hasBegun = true;
        owner.isAway = true;
        owner.presence = 0.0f;
        owner.endCarry();
        owner.applyFade();
        owner.veil.setVisible (false);
        owner.nebula.setHand ({});
        owner.nebula.setLight (1.0f, 0.0f);
        window.isAway = false;
        window.placeGlass();
        window.applyFade();
        owner.nebula.addAndMakeVisible (guard);
        guard.setBounds (owner.nebula.getLocalBounds());
        owner.nebula.setFeed (interlude.plugin().visualFeed());
        interlude.start();
    }

    void touched (const juce::MouseEvent& e)
    {
        held = nullptr;
        for (auto* control : window.controls)
            if (control->isShowing() && control->getLocalBounds().contains (control->getLocalPoint (e.eventComponent, e.getPosition())))
                held = &control->parameter();
        isHeld = held != nullptr;
        pull = 0.0f;
        const double t = interlude.now(), now = 0.001 * juce::Time::getMillisecondCounterHiRes();
        if (t < 0.5 || now - lastTouch < 0.7)
            return;
        lastTouch = now;
        if (interlude.anger() >= 0.0)
            return;
        if (t > Interlude::impact() + 1.2)   // it has shown everything, and lets go
            return interlude.letGo (0.9f);
        static constexpr std::array lines { "What are you trying to do?", "Excuse me? I'm playing.", "Touch me again. I dare you.", "" };
        answer = lines[static_cast<std::size_t> (juce::jmin (touches, static_cast<int> (lines.size()) - 1))];
        answerPlace = e.getEventRelativeTo (&guard).position;
        answerAge = 0.0f;
        if (++touches >= static_cast<int> (lines.size()))
            interlude.enrage();
    }

    // What it says when it is touched, beside the mouse, and what it shouts.
    void paintWords (juce::Graphics& g)
    {
        const float scale = static_cast<float> (guard.getWidth()) / static_cast<float> (designWidth);
        g.addTransform (juce::AffineTransform::scale (scale));
        if (answerAge < 2.4f && answer.isNotEmpty())
        {
            g.setOpacity (1.0f);
            const float shown = smoothFade (answerAge / 0.12f) * smoothFade ((2.4f - answerAge) / 0.4f);
            const auto font = mediumFont (20.0f);
            const float width = juce::GlyphArrangement::getStringWidth (font, answer) + 44.0f;
            const auto place = answerPlace / scale;
            const juce::Rectangle<float> box { juce::jlimit (12.0f, designWidth - width - 12.0f, place.x + 18.0f), juce::jlimit (80.0f, designHeight - 60.0f, place.y - 58.0f), width, 46.0f };
            g.setColour (colour::background.withAlpha (0.92f * shown));
            g.fillRoundedRectangle (box, 10.0f);
            g.setColour (colour::ink.withAlpha (0.35f * shown));
            g.drawRoundedRectangle (box, 10.0f, 1.0f);
            drawText (g, answer, font, colour::ink.withAlpha (shown), box, juce::Justification::centred);
        }
        if (shout.isNotEmpty())
        {
            const auto font = titleFont (shoutSize);
            const juce::Rectangle<float> area { shoutAt.x, shoutAt.y + 150.0f, designWidth, 160.0f };
            if (window.view != View::main)   // over the panels
            {
                g.setColour (colour::background.withAlpha (0.72f));
                g.fillRect (area.withX (-40.0f).withWidth (designWidth + 80.0f).reduced (0.0f, 14.0f));
            }
            drawText (g, shout, font, colour::background.withAlpha (0.8f), area.translated (3.0f, 4.0f), juce::Justification::centred);
            drawText (g, shout, font, colour::ink, area, juce::Justification::centred);
        }
    }

    // It is angry: the views change on their own, the controls shake loose, and in the end they fall out of the window.
    void rage (double t)
    {
        using I = Interlude;
        answerAge = 9.0f;
        if (window.links.carry.has_value())
            window.endCarry();
        const bool isWild = t >= I::outburst && t < I::exhaustion, isCalm = owner.nebula.isCalm();
        const double since = t - I::outburst;
        const int bar = static_cast<int> (since / (4.0 * I::beat));
        const auto wildness = static_cast<float> (juce::jlimit (0.0, 1.0, since / (I::exhaustion - I::outburst)));
        constexpr double fallAt = I::exhaustion - 2.0 * I::beat;

        struct Line { double from; const char* text; float size; };
        static constexpr std::array lines { Line { 0.30, "That's it.", 54.0f }, Line { I::outburst, "YOU LIKE KNOBS?", 84.0f }, Line { I::outburst + 4.0 * I::beat, "HAVE ALL THE KNOBS", 92.0f },
                                            Line { I::outburst + 8.0 * I::beat, "HAPPY NOW?", 108.0f }, Line { I::outburst + 12.0 * I::beat, "ANYTHING ELSE?", 116.0f }, Line { I::outburst + 16.0 * I::beat, "AAAAAAAAAAAAAH", 132.0f },
                                            Line { fallAt, "", 0.0f }, Line { I::sulking - 0.6, "...", 54.0f }, Line { I::sulking + 0.5, "Fine.", 54.0f }, Line { I::calm - 0.35, "", 0.0f } };
        shout = {};
        for (const auto& line : lines)
            if (t >= line.from)
            {
                shout = line.text;
                shoutSize = line.size;
            }
        const auto shaken = [&] (float amount) { return isWild && ! isCalm ? juce::Point { amount * (dice.nextFloat() - 0.5f), amount * (dice.nextFloat() - 0.5f) } : juce::Point<float> {}; };
        shoutAt = t < fallAt ? shaken (6.0f + 16.0f * wildness) : juce::Point<float> {};

        // Never more than a change in a second or so, so that nothing flashes.
        if (t >= fallAt - 0.3 || t < I::outburst)
            showView (t < I::outburst ? window.view : View::main);
        else
        {
            const int half = static_cast<int> (since / (2.0 * I::beat));
            static constexpr std::array order { View::main, View::adv, View::adv, View::fx, View::adv, View::fx, View::main, View::adv, View::fx, View::main };
            showView (order[static_cast<std::size_t> (juce::jlimit (0, static_cast<int> (order.size()) - 1, half))]);
            if (window.view == View::fx)
                openEffect (half % 3);
        }
        if (isWild && bar >= 2 && ! isRenamed)
        {
            isRenamed = true;
            Preset name;
            name.name = "Leave me alone";
            name.artist = "ORBITAL SYSTEM";
            interlude.plugin().setPreset (name);
            for (auto* control : window.controls)
            {
                control->setTitle ("NO");
                control->repaint();
            }
        }
        if (! isCalm)
        {
            const auto turned = [] (juce::Component& c, float angle, juce::Point<float> by)
            {
                const auto middle = c.getBounds().toFloat().getCentre();
                c.setTransform (juce::AffineTransform::rotation (angle, middle.x, middle.y).translated (by));
            };
            if (t < fallAt)
            {
                for (auto* control : window.controls)
                    if (control->isShowing() && isWild)
                        turned (*control, 0.9f * wildness * wildness * (dice.nextFloat() - 0.5f), shaken (6.0f + 36.0f * wildness));
            }
            else
            {
                int i = 0;
                for (auto* child : window.main.getChildren())
                {
                    const double fallen = juce::jmax (0.0, t - fallAt - 0.09 * (i * 5 % 7));
                    turned (*child, static_cast<float> (fallen * (i % 2 == 0 ? 1.1 : -0.8)), { static_cast<float> (fallen * (i % 3 - 1) * 60.0), static_cast<float> (720.0 * fallen * fallen) });
                    ++i;
                }
            }
        }
        owner.nebula.setStorm (isWild ? 0.35f + 0.65f * wildness : 0.0f);
        light = static_cast<float> (t < I::outburst ? 1.0 - 0.75 * smoothFade (static_cast<float> (t / 0.4)) : t < fallAt ? 0.25 + 0.75 * smoothFade (static_cast<float> (since / 0.4))
                                                                                  : 1.0 - 0.8 * smoothFade (static_cast<float> ((t - fallAt) / 1.4)));
        window.presence = t < fallAt ? 1.0f : isCalm ? smoothFade (static_cast<float> ((I::exhaustion + 0.3 - t) / 0.8)) : smoothFade (static_cast<float> ((I::exhaustion + 0.6 - t) / 0.3));
    }

    void release()
    {
        isHeld = false;
        springFrom = pull;
        sinceRelease = 0.0;
    }

    void showView (View wanted)
    {
        if (window.view != wanted)
            window.showView (wanted);
    }

    // An LFO goes from its tab to a knob, as the mouse would take it. Places are in design pixels.
    void carry (double t)
    {
        struct Drag { int lfo; ModTarget target; double from, to; };
        static const std::array drags { Drag { 0, ModTarget::size, lfosAt + 0.3, lfosAt + 1.4 }, Drag { 1, ModTarget::shape, lfosAt + 1.75, lfosAt + 2.65 } };
        for (std::size_t i = 0; i < drags.size(); ++i)
        {
            const auto& d = drags[i];
            if (linked[i] || t < d.from)
                continue;
            const auto centre = [this] (const juce::Component& c) { return window.adv.getLocalPoint (&c, c.getLocalBounds().toFloat().getCentre()); };
            const auto* knob = [&]() -> ValueControl*
            {
                for (auto* control : window.controls)
                    if (control->modTarget() == d.target && window.adv.isParentOf (control))
                        return control;
                return nullptr;
            }();
            if (knob == nullptr)
                continue;
            auto& tabs = window.adv.lfos().tabs;
            const auto width = static_cast<float> (tabs.getWidth()) / static_cast<float> (numLfos);
            const auto tab = window.adv.getLocalPoint (&tabs, juce::Point { width * (static_cast<float> (d.lfo) + 0.5f), 0.5f * static_cast<float> (tabs.getHeight()) });
            if (! window.links.carry.has_value())
            {
                tabs.choose (d.lfo);
                window.links.carry = LfoLinks::Carry { d.lfo, tab, tab, View::adv };
            }
            const float u = smoothFade (static_cast<float> ((t - d.from) / (d.to - d.from - 0.12)));
            window.links.carry->now = tab + (centre (*knob) - tab) * u + juce::Point { 0.0f, -46.0f * std::sin (u * juce::MathConstants<float>::pi) };
            window.followCarried();
            if (t >= d.to)
            {
                window.dropCarried();
                linked[i] = true;
            }
        }
    }

    // False once it is over.
    bool follow (float seconds)
    {
        const double t = interlude.now();
        if (interlude.anger() < 0.0)
            stalled = t > lastTime ? 0.0 : stalled + seconds;   // the host may stop calling the plugin at any time
        lastTime = t;
        if (interlude.hasEnded() || stalled > 1.0)
            return false;
        sinceRelease += seconds;
        const auto spring = static_cast<float> (std::exp (-sinceRelease / 0.16) * std::cos (sinceRelease * 24.0));
        if (const double anger = interlude.anger(); anger >= 0.0)
        {
            stalled = anger > lastAnger ? 0.0 : stalled + seconds;
            lastAnger = anger;
            if (stalled > 1.0)
                return false;
            interlude.follow (t);
            rage (anger);
            window.applyFade();
            window.timerCallback();
            owner.nebula.setLight (light, 0.0f);
            guard.toFront (false);
            guard.repaint();
            return true;
        }
        if (answerAge < 2.5f)
        {
            answerAge += seconds;
            guard.repaint();
        }
        interlude.follow (t, held, isHeld ? pull : springFrom * spring);

        const double ends = Interlude::impact();
        if (t > ends - 0.05)
            showView (View::main);
        else if (t > sinkAt)
        {
            if (window.links.carry.has_value())
                window.endCarry();
            openEffect (2);
            showView (View::fx);
        }
        else if (t > lfosAt)
        {
            showView (View::adv);
            carry (t);
        }
        else if (t > fxAt)
        {
            openEffect (0);
            showView (View::fx);
        }
        else if (t > advAt)
            showView (View::adv);
        if (t > sinkAt - 0.05 && linked != decltype (linked) {} && ! isCleared)
        {
            isCleared = true;
            interlude.plugin().setLfoAmount (0, ModTarget::size, {});
            interlude.plugin().setLfoAmount (1, ModTarget::shape, {});
        }
        // The controls come with the drop and leave with the last impact.
        window.presence = smoothFade (static_cast<float> ((t + 0.05) / 0.25)) * smoothFade (static_cast<float> ((ends + 1.1 - t) / 0.9));
        window.applyFade();
        window.timerCallback();
        guard.toFront (false);
        return true;
    }

    void openEffect (int panel)
    {
        if (interlude.plugin().fxPanel != panel)
            window.fx.open (panel);
    }

    NebulaEditor& owner;
    Interlude& interlude;
    NebulaEditor window;
    Guard guard { *this };
    bool hasBegun = false, isHeld = false, isCleared = false;
    std::array<bool, 2> linked {};
    const juce::RangedAudioParameter* held = nullptr;
    float pull = 0.0f, springFrom = 0.0f;
    double sinceRelease = 9.0, lastTouch = 0.0, lastTime = -100.0, stalled = 0.0;
    int touches = 0;
    double lastAnger = -1.0;
    bool isRenamed = false;
    juce::String answer, shout;
    juce::Point<float> answerPlace, shoutAt;
    float answerAge = 9.0f, shoutSize = 0.0f, light = 1.0f;
    juce::Random dice;
};

void NebulaEditor::EndGuest::operator() (Guest* g) const { delete g; }

void NebulaEditor::followGuest (const visual::Stage& now, float seconds)
{
    if (guest == nullptr)
    {
        if (presence < 1.0f)
        {
            presence = juce::jmin (1.0f, presence + seconds / 0.9f);
            applyFade();
        }
        // While the heart beats there is time to get ready.
        if (now.heart > 0.03f && Interlude::exists() && ! processor.isNonRealtime())
            guest.reset (new Guest { *this, processor.beginInterlude() });
        return;
    }
    if (! guest->hasBegun)
    {
        if (now.isFromHeart && ! now.exploded && guest->interlude.isReady())
            guest->begin();
        else if (now.heart <= 0.0f)
            return endGuest();
        else
            return;
    }
    if (! guest->follow (seconds))
        endGuest();
}

void NebulaEditor::endGuest()
{
    const bool wasSeen = guest->hasBegun;
    const bool wasAngry = guest->interlude.anger() >= 0.0;
    if (wasSeen)
    {
        nebula.setFeed (processor.visualFeed());
        nebula.setStorm (0.0f);
    }
    guest.reset();
    processor.endInterlude();
    if (! wasSeen)
        return;
    isAway = false;
    stage = {};
    header.setOpacity (1.0f, 1.0f);
    placeGlass();
    applyFade();
    links.say (wasAngry ? "Your settings are just as you left them. Happy?" : "Your settings are just as you left them", wasAngry ? 5.0f : 3.0f);
}

void NebulaEditor::resizeGuest()
{
    if (guest == nullptr)
        return;
    guest->window.setSize (getWidth(), getHeight());
    guest->guard.setBounds (nebula.getLocalBounds());
}

} // namespace nebula::ui
