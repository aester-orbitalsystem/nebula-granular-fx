#include "ValueControl.h"

#include "Hints.h"
#include "TypedValue.h"

namespace nebula::ui
{

namespace
{
constexpr float keyStep = 0.02f;
constexpr float fineRatio = 200.0f / 900.0f;   // with Shift
constexpr float wheelRatio = 0.065f;         // a notch of a usual wheel is 0.23, so it moves 1.5 %
constexpr float wheelStepRatio = 3.2f;        // for a few whole steps: a notch moves one
constexpr juce::uint32 wheelPauseMs = 600;
constexpr float stillClick = 3.0f;            // a press on the number that moves less is a click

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

static std::unique_ptr<juce::HostProvidedContextMenu> hostMenuFor (juce::Component& component, juce::RangedAudioParameter& parameter)
{
    auto* editor = component.findParentComponentOfClass<juce::AudioProcessorEditor>();
    auto* host = editor != nullptr ? editor->getHostContext() : nullptr;
    return host != nullptr ? host->getContextMenuForParameter (&parameter) : nullptr;
}

static MenuItems itemsOf (const juce::PopupMenu& menu)
{
    MenuItems items;
    for (juce::PopupMenu::MenuItemIterator i { menu }; i.next();)
    {
        const auto& item = i.getItem();
        if (item.isSeparator)
            items.push_back (MenuItem::line());
        else if (item.isSectionHeader)
            items.push_back (MenuItem::header (item.text));
        else
            items.push_back ({ .text = item.text, .action = item.action, .ticked = item.isTicked, .enabled = item.isEnabled,
                               .more = item.subMenu != nullptr ? itemsOf (*item.subMenu) : MenuItems {} });
    }
    return items;
}

// What the host offers for a parameter, or one item that opens the host's own menu when it does not say what is in it.
static MenuItems hostItems (juce::Component& component, juce::RangedAudioParameter& parameter)
{
    const std::shared_ptr<juce::HostProvidedContextMenu> host = hostMenuFor (component, parameter);
    if (host == nullptr)
        return {};
    auto items = itemsOf (host->getEquivalentPopupMenu());
    if (std::none_of (items.begin(), items.end(), [] (const MenuItem& item) { return item.kind == MenuItem::Kind::choice; }))
        items = { { .text = "DAW menu", .action = [host, place = component.findParentComponentOfClass<juce::AudioProcessorEditor>()->getMouseXYRelative()] { host->showNativeMenu (place); } } };
    return items;
}

bool showHostMenu (juce::Component& component, juce::RangedAudioParameter& parameter)
{
    auto* menu = Menu::of (component);
    auto items = hostItems (component, parameter);
    if (menu == nullptr || items.empty())
        return false;
    menu->openAtMouse (component, std::move (items));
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
    stopTyping();   // it was for the other value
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

void ValueControl::setLinks (LfoLinks& l)
{
    links = &l;
    showLinks();
}

void ValueControl::showLinks()
{
    if (links == nullptr)
        return;
    Look now;
    const bool isLfoSetting = parameter().getParameterID().startsWith ("lfo");
    if (target != ModTarget::off)
        for (int lfo = 0; lfo < numLfos; ++lfo)
        {
            now.amounts[static_cast<std::size_t> (lfo)] = links->amount ({ lfo, target });
            now.depths[static_cast<std::size_t> (lfo)] = links->depth (lfo);
            // In steps too small to see, so that a still LFO redraws nothing.
            if (now.amounts[static_cast<std::size_t> (lfo)].has_value())
                now.values[static_cast<std::size_t> (lfo)] = 0.002f * std::round (500.0f * links->value (lfo));
        }
    if (links->carry.has_value())
    {
        now.carried = links->carry->lfo;
        now.isUnder = target != ModTarget::off && links->under == target;
        now.visible = target != ModTarget::off ? 1.0f : link::faded;
    }
    else if (links->hovered >= 0 && ! isLfoSetting)
        now.visible = target != ModTarget::off && now.amounts[static_cast<std::size_t> (links->hovered)].has_value() ? 1.0f : link::faded;
    now.isAsleep = asleep && ! links->carry.has_value();
    now.inUse = lfoInUse().value_or (-1);
    if (now == look && bounce() <= 0.0f)
        return;
    look = now;
    setAlpha (look.visible * (look.isAsleep ? link::asleep : 1.0f));
    repaint();
}

void ValueControl::setAsleep (bool isAsleep)
{
    asleep = isAsleep;
    if (links != nullptr)
        showLinks();
}

int ValueControl::numLinks() const
{
    return static_cast<int> (std::count_if (look.amounts.begin(), look.amounts.end(), [] (const auto& amount) { return amount.has_value(); }));
}

float ValueControl::placeWith (float shift) const
{
    Modulation m;
    m.add (target, shift);
    return movedByLfos (parameter(), target, synced && second != nullptr, m);
}

std::pair<float, float> ValueControl::reach (int lfo, float amount) const
{
    const float far = std::abs (amount * links->depth (lfo)), a = placeWith (-far), b = placeWith (far);
    return { juce::jmin (a, b), juce::jmax (a, b) };
}

std::vector<ValueControl::Reach> ValueControl::reaches (bool withCarried) const
{
    std::vector<Reach> result;
    if (links == nullptr || target == ModTarget::off)
        return result;
    for (int lfo = 0; lfo < numLfos; ++lfo)
    {
        auto amount = links->amount ({ lfo, target });
        if (! amount.has_value() && withCarried && look.isUnder && look.carried == lfo)
            amount = link::firstAmount;
        if (! amount.has_value())
            continue;
        const auto [from, to] = reach (lfo, *amount);
        result.push_back ({ lfo, *amount, from, to, placeWith (*amount * links->value (lfo)) });
    }
    return result;
}

std::optional<int> ValueControl::lfoInUse() const
{
    if (linkDrag.has_value())
        return linkDrag->grip.lfo;
    if (links == nullptr || links->carry.has_value() || dragging != nullptr)
        return {};
    if (hovered.has_value())
        return hovered->lfo;
    if (const auto dropped = links->dropped(); dropped.has_value() && dropped->target == target)
        return dropped->lfo;
    return {};
}

float ValueControl::bounce() const
{
    const bool isNew = links != nullptr && target != ModTarget::off && ! linkDrag.has_value() && links->dropped().has_value() && links->dropped()->target == target;
    return isNew ? 1.3f + 1.25f * static_cast<float> (std::sin (0.007 * juce::Time::getMillisecondCounterHiRes())) : 0.0f;
}

juce::Colour ValueControl::carriedTint() const
{
    if (look.carried < 0 || target == ModTarget::off)
        return juce::Colours::transparentBlack;
    return link::colourOf (look.carried).withAlpha (look.isUnder ? link::tintUnderMouse : link::tint);
}

bool ValueControl::isInUse() const
{
    return dragging != nullptr || isTyping() || isMouseOver() || isFocusedByKeys (*this);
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

juce::String ValueControl::restingHint() const { return addedHint.isNotEmpty() ? addedHint : hintFor (first->parameter.getParameterID()); }

void ValueControl::showAdded (float place, const juce::String& hint)
{
    if (std::abs (std::exchange (addedTo, place) - place) > 0.0f)
        repaint();
    if (std::exchange (addedHint, hint) != hint && ! hovered.has_value())
        setHelpText (restingHint());
}

void ValueControl::setHovered (std::optional<Grip> grip)
{
    if (std::exchange (hovered, grip) == grip)
        return;
    setHelpText (grip.has_value() ? LfoLinks::hintFor ({ grip->lfo, target }, grip->isArc ? "Pull the arc" : "Drag up or down") : restingHint());
    setMouseCursor (! grip.has_value() ? juce::MouseCursor::NormalCursor : grip->isArc ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::UpDownResizeCursor);
    changed();
}

void ValueControl::mouseMove (const juce::MouseEvent& e)
{
    setHovered (links != nullptr ? gripAt (e.position) : std::nullopt);
    if (const bool isOver = ! hovered.has_value() && numberArea().contains (e.position); std::exchange (overNumber, isOver) != isOver)
        repaint();
}

void ValueControl::mouseExit (const juce::MouseEvent&)
{
    overNumber = false;
    setHovered ({});
    changed();
}

// The LFOs first, then what the host offers for the parameter.
void ValueControl::showMenu()
{
    if (links == nullptr || target == ModTarget::off)
    {
        showHostMenu (*this, parameter());
        return;
    }
    auto* menu = Menu::of (*this);
    if (menu == nullptr)
        return;
    MenuItems items;
    for (int lfo = 0; lfo < numLfos; ++lfo)
    {
        const LfoLinks::Link l { lfo, target };
        const auto amount = links->amount (l);
        const auto name = " LFO " + juce::String (lfo + 1);
        items.push_back ({ .text = amount.has_value() ? "Remove" + name + " (" + shownAmount (*amount) + ")" : "Move with" + name,
                           .action = [safe = juce::Component::SafePointer<ValueControl> { this }, l, isLinked = amount.has_value()]
                           {
                               if (safe != nullptr)
                                   isLinked ? safe->links->remove (l) : safe->links->drop (l);
                           },
                           .colour = link::colourOf (lfo) });
    }
    if (auto theirs = hostItems (*this, parameter()); ! theirs.empty())
    {
        items.push_back (MenuItem::line());
        items.insert (items.end(), theirs.begin(), theirs.end());
    }
    menu->openAtMouse (*this, std::move (items));
}

// The end of the arc follows the mouse. The dot counts how far the mouse goes.
void ValueControl::dragLink (const juce::MouseEvent& e)
{
    auto& drag = *linkDrag;
    if (! drag.started && e.position.getDistanceFrom (last) < 2.0f)
        return;
    drag.started = true;
    const float ratio = e.mods.isShiftDown() ? link::fine : 1.0f;
    const int lfo = drag.grip.lfo;
    if (drag.grip.isArc)
    {
        drag.place += ratio * (placeAt (e.position) - placeAt (last));
        const float wanted = drag.place + drag.offset;
        const bool isUpper = wanted >= proportion();
        float low = 0.0f, high = 1.0f;
        for (int i = 0; i < 16; ++i)
        {
            const float middle = 0.5f * (low + high);
            const auto [from, to] = reach (lfo, middle);
            ((isUpper ? to < wanted : from > wanted) ? low : high) = middle;
        }
        drag.exact = std::copysign (high, drag.exact);
    }
    else
        drag.exact = juce::jlimit (-1.0f, 1.0f, drag.exact - ratio * (e.position.y - last.y) / link::dragForAll);
    last = e.position;
    links->set ({ lfo, target }, std::abs (drag.exact) < link::snap ? 0.0f : drag.exact);
    showLinks();
}

void ValueControl::mouseDown (const juce::MouseEvent& e)
{
    pressedNumber = false;
    pressBefore = std::exchange (press, links != nullptr ? gripAt (e.position) : std::nullopt);
    if (e.mods.isPopupMenu())
    {
        showMenu();
        return;
    }
    last = e.position;
    if (press.has_value())
    {
        const float amount = links->amount ({ press->lfo, target }).value_or (0.0f), place = placeAt (e.position);
        const auto [from, to] = reach (press->lfo, amount);
        linkDrag = LinkDrag { *press, amount, (place >= proportion() ? to : from) - place, place };
        changed();
        return;
    }
    dragging = &active();
    dragging->attachment.beginGesture();
    exact = proportion();
    pressedNumber = numberArea().contains (e.position);
    if (const float place = clicked (e.position); place >= 0.0f && ! e.mods.isShiftDown())
        setProportion (place);
    changed();
}

void ValueControl::mouseDrag (const juce::MouseEvent& e)
{
    if (linkDrag.has_value())
        return dragLink (e);
    if (dragging == nullptr || (pressedNumber && e.position.getDistanceFrom (last) < stillClick))
        return;
    pressedNumber = overNumber = false;
    const float ratio = e.mods.isShiftDown() ? fineRatio : 1.0f;
    setProportion (exact + ratio * dragged (e.position - last));
    last = e.position;
}

void ValueControl::mouseUp (const juce::MouseEvent&)
{
    if (const auto drag = std::exchange (linkDrag, {}); drag.has_value() && drag->started)
        links->finish();
    const bool isClick = std::exchange (pressedNumber, false) && dragging != nullptr;
    endDrag();
    changed();
    if (isClick)
        startTyping (false);
}

void ValueControl::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || press != pressBefore)
        return;
    linkDrag.reset();
    endDrag();      // the second click also began a drag
    stopTyping();   // or opened the field
    if (press.has_value())
    {
        links->remove ({ press->lfo, target });
        setHovered ({});
        return;
    }
    reset();
}

void ValueControl::reset() { setInOneStep (resetTo >= 0.0f ? resetTo : parameter().getDefaultValue()); }

bool ValueControl::isTyping() const { return field != nullptr && field->isVisible(); }

void ValueControl::startTyping (bool withKeys)
{
    if (isTyping() || (links != nullptr && links->carry.has_value()))
        return;
    if (field == nullptr)
    {
        field = std::make_unique<Field>();
        dressField (*field, textFont (15.0f));
        field->setIndents (3, 0);
        field->setTitle (getTitle());
        field->setComponentID ("typed");
        field->setInputRestrictions (16);
        // These come a moment after the key or the click, when the field may be closed already.
        field->onReturnKey = [this] { takeTyped(); };
        field->onEscapeKey = [this] { stopTyping(); };
        field->onFocusLost = [this] { if (! field->hasKeyboardFocus (true)) stopTyping(); };
        field->onSecondClick = [this]
        {
            stopTyping();
            reset();
        };
        addChildComponent (*field);
    }
    typedWithKeys = withKeys;
    overNumber = false;
    field->isNew = true;
    field->setBounds (numberArea().toNearestInt());
    field->setJustification (juce::Justification::centred);
    textBefore = text();
    field->setText (textBefore, false);
    field->setVisible (true);
    if (field->isShowing())
        field->grabKeyboardFocus();
    field->selectAll();
    changed();
}

void ValueControl::stopTyping()
{
    if (! isTyping())
        return;
    if (field->hasKeyboardFocus (true))
    {
        if (typedWithKeys)
            grabKeyboardFocus();
        else
            unfocusAllComponents();   // so that the host gets its keys back
    }
    field->setVisible (false);
    changed();
}

void ValueControl::takeTyped()
{
    if (! isTyping())
        return;
    const auto typed = field->getText();
    const bool isUntouched = typed == textBefore;   // it may be rounded, so it must not be taken as the value
    const auto value = typedValue (typed, parameter(), text());
    stopTyping();
    if (! isUntouched && value.has_value())
        setInOneStep (parameter().convertTo0to1 (*value));
}

void ValueControl::drawNumber (juce::Graphics& g, const juce::Font& font, juce::Justification justification)
{
    if (isTyping())
        return;
    const auto area = numberArea();
    drawText (g, text(), font, colour::ink, area, justification);
    if (! overNumber)
        return;
    const float width = juce::GlyphArrangement::getStringWidth (font, text());
    const float left = justification.testFlags (juce::Justification::right) ? area.getRight() - width
                       : justification.testFlags (juce::Justification::left) ? area.getX()
                                                                              : area.getCentreX() - 0.5f * width;
    g.setColour (colour::accent);
    g.fillRect (left, area.getCentreY() + 0.62f * font.getHeight(), width, 1.5f);
}

void ValueControl::Field::paint (juce::Graphics& g)
{
    const auto box = getLocalBounds().toFloat();
    g.setColour (colour::field);
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (colour::accent);
    g.drawRoundedRectangle (box.reduced (0.5f), 5.0f, 1.0f);
    TextEditor::paint (g);
}

void ValueControl::Field::mouseDown (const juce::MouseEvent& e)
{
    if (std::exchange (isNew, false) && e.getNumberOfClicks() > 1)
        juce::NullCheckedInvocation::invoke (onSecondClick);
    else
        TextEditor::mouseDown (e);
}

float ValueControl::wholeSteps() const
{
    const auto& range = parameter().getNormalisableRange();
    return range.interval > 0.0f ? range.getRange().getLength() / range.interval : 1.0e6f;
}

void ValueControl::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (dragging != nullptr || linkDrag.has_value() || isTyping())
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
    if (isTyping())
        return code != juce::KeyPress::tabKey;   // what the field left over is not for the value, nor for the host
    if (code == juce::KeyPress::returnKey && isFocusedByKeys (*this))
    {
        startTyping (true);
        return true;
    }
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
