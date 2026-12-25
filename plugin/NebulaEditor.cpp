#include "NebulaEditor.h"

#include "RandomSound.h"
#include "ui/Hints.h"

namespace nebula::ui
{

namespace
{
constexpr int smallestWidth = designWidth / 2;
constexpr int largestWidth = designWidth * 2;
constexpr int fullWidth = 1080;   // the window at 100 %
constexpr int windowPercents[] { 75, 100, 125, 150 };

// The full size, unless the screen is too small for it.
int firstWidth()
{
    const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    const int available = display != nullptr ? display->userBounds.getWidth() : fullWidth;
    return available >= fullWidth + 100 ? fullWidth : fullWidth * 3 / 4;
}
}

NebulaEditor::NebulaEditor (NebulaProcessor& p, const juce::File& presetsFolder, NebulaView* shared)
    : AudioProcessorEditor (p), processor (p), ownView (shared == nullptr ? std::make_unique<NebulaView> (p.visualFeed(), p.nebulaOpening) : nullptr), nebula (shared == nullptr ? *ownView : *shared), header (p), main (p), library (presetsFolder), browser (p, library), adv (p, links), fx (p, links), levels (p), corners (p),
      sync (p.parameter (id::sync), [this] (float on)
      {
          main.setSynced (on >= 0.5f);
          adv.setSynced (on >= 0.5f);
          fx.setSynced (on >= 0.5f);
      }),
      isGuest (shared != nullptr), isAway (isGuest), presence (isGuest ? 0.0f : 1.0f)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);   // otherwise the first control gets the host's keys as soon as the window is clicked
    addMouseListener (this, true);
    if (! isGuest)
        addAndMakeVisible (nebula);
    nebula.addAndMakeVisible (main);
    nebula.addChildComponent (browser);
    nebula.addChildComponent (levels);
    nebula.addChildComponent (adv);
    nebula.addChildComponent (fx);
    nebula.addAndMakeVisible (corners);
    nebula.addAndMakeVisible (header);
    nebula.addChildComponent (about);
    nebula.addAndMakeVisible (carried);
    nebula.addChildComponent (menu);
    nebula.addChildComponent (veil);
    const juce::Rectangle<int> whole { designWidth, designHeight };
    for (auto* layer : std::initializer_list<juce::Component*> { &main, &browser, &levels, &adv, &fx, &corners, &about, &carried, &menu, &veil })
        layer->setBounds (whole);
    for (auto* view : std::initializer_list<juce::Component*> { &main, &browser, &levels, &adv, &fx, &corners })
        view->setInterceptsMouseClicks (false, true);
    header.setBounds (whole.withHeight (grid::header));
    main.addAndMakeVisible (caption);
    caption.setBounds (48, 358, 640, 60);
    about.onClose = [this] { showAbout (false); };
    about.onLooksForVersions = [this] (bool on)
    {
        if (updates == nullptr)
            return;
        updates->setOn (on);
        updates->look();
        showUpdates();
    };
    if (p.wrapperType != juce::AudioProcessor::wrapperType_Undefined)   // not in tests or the preview
        useUpdates (*p.updates);
    header.about.onClick = [this] { showAbout (! about.isOpen()); };
    header.main.onClick = [this]
    {
        showBrowser (false);
        showView (View::main);
    };
    header.preset.onClick = [this] { showBrowser (! browser.isOpen()); };
    header.save.onClick = [this] { showBrowser (! browser.isSaving(), true); };
    header.previous.onClick = [this] { stepPreset (-1); };
    header.next.onClick = [this] { stepPreset (1); };
    main.random.onLand = [this] { drawSound(); };
    main.random.onMenu = [this]
    {
        const bool none = processor.locks.isEmpty();
        menu.openAtMouse (main.random, { { .text = none ? "Nothing is locked" : "Unlock everything", .action = [this] { processor.locks.clear(); showLocks(); }, .enabled = ! none } });
    };
    browser.onChange = [this]
    {
        header.setSaving (browser.isSaving());
        showPreset();
    };
    browser.onClose = [this] { showBrowser (false); };
    showPreset();
    header.adv.onClick = [this] { showView (View::adv); };
    header.fx.onClick = [this] { showView (View::fx); };
    fx.onFade = [this] { applyFade(); };
    fx.onMove = [this] { placeGlass(); };
    for (auto* part : std::initializer_list<juce::Component*> { &main, &levels, &adv, &fx, &corners })
        part->addMouseListener (&hover, true);
    const std::function<void (juce::Component&)> findControls = [&] (juce::Component& in)
    {
        for (auto* child : in.getChildren())
        {
            if (auto* control = dynamic_cast<ValueControl*> (child))
                controls.push_back (control);
            if (auto* knob = dynamic_cast<Knob*> (child))
                knob->setLocks (processor.locks);
            if (auto* lock = dynamic_cast<NameLock*> (child))
                nameLocks.push_back (lock);
            findControls (*child);
        }
    };
    for (auto* part : std::initializer_list<juce::Component*> { &main, &levels, &adv, &fx })
        findControls (*part);
    for (auto* control : controls)
        control->setLinks (links);
    // ADV and FX show the same LFO.
    links.onChoose = adv.lfos().onChoose = fx.lfos().onChoose = [this] (int lfo)
    {
        adv.lfos().tabs.choose (lfo);
        fx.lfos().tabs.choose (lfo);
    };
    links.onCarry = [this] { followCarried(); };
    links.onDrop = [this] { dropCarried(); };
    menu.onHint = [this] (const juce::String& hint)
    {
        menuHint = hint;
        updateHint();
    };
    header.settings.onClick = [this] { showSettings(); };
    corners.panic.onClick = [this]
    {
        processor.panic();
        sincePanic = 0.0f;
    };
    corners.bypass.onStateChange = [this]
    {
        corners.bypass.setHelpText (corners.bypass.getToggleState() ? juce::String { "Bypassed: the sound goes through untouched. Click to come back" } : hintFor ("bypass"));
        if (corners.bypass.isOver())
            showHintOf (&corners.bypass);
    };
    corners.bypass.onStateChange();
    bypassed = processor.isBypassed() ? 1.0f : 0.0f;
    showView (View::main);
    fade.finish();
    if (! isGuest)
        nebula.setMode (static_cast<NebulaMode> (processor.nebulaMode.load()));
    sync.sendInitialUpdate();

    const int saved = processor.windowWidth;
    const int width = saved > 0 ? juce::jlimit (smallestWidth, largestWidth, saved) : firstWidth();
    setResizable (true, false);
    setResizeLimits (smallestWidth, smallestWidth / 2, largestWidth, largestWidth / 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (designWidth) / designHeight);
    setSize (width, width * designHeight / designWidth);
    if (! isGuest)
        startTimerHz (60);
}

void NebulaEditor::showModulation()
{
    links.refresh();
    const auto moved = links.moved();
    const auto modulation = processor.visualFeed().modulation();
    main.showModulation (modulation, moved);
    adv.showModulation (modulation, moved);
    fx.showModulation (modulation, moved);
    showLinks();
}

void NebulaEditor::showLinks()
{
    for (auto* control : controls)
        control->showLinks();
    adv.showLinks();
    fx.showLinks();
    const auto now = processor.settings();
    header.fx.setMark (view != View::fx && (now.recast.on || now.sift.on || now.smear.on || now.aurora.on || now.comb.on || now.sink.on));
    updateHint();
}

namespace
{
constexpr double secondsToSwitch = 0.38;   // with an LFO held over the name of another view
}

void NebulaEditor::followCarried()
{
    juce::Component* const parts[] { &main, &adv, &fx };
    const auto place = links.carry->now;
    const auto* control = dynamic_cast<const ValueControl*> (parts[static_cast<std::size_t> (view)]->getComponentAt (place));
    if (control == nullptr && view != View::main)
        control = dynamic_cast<const ValueControl*> (levels.getComponentAt (place));
    links.under = control != nullptr ? control->modTarget() : ModTarget::off;

    const auto* waiting = view == View::fx && control == nullptr ? fx.waitingAt (place) : nullptr;
    const juce::Component* over = waiting;
    for (const auto* button : header.views())
        if (button->getBounds().toFloat().contains (place) && ! button->getToggleState())
            over = button;
    if (std::exchange (held, over) != over)
        heldSince = 0.001 * juce::Time::getMillisecondCounterHiRes();
    carryHint = links.under != ModTarget::off ? juce::String {}
                : control != nullptr          ? "An LFO cannot move " + control->getTitle()
                : waiting != nullptr          ? "Hold it here to open " + waiting->getName()
                                              : juce::String { "Drop it on a knob, or hold it over another tab" };
    carried.follow (view);
    showLinks();
}

void NebulaEditor::endCarry()
{
    links.carry.reset();
    links.under = ModTarget::off;
    links.hovered = -1;
    held = nullptr;
    carryHint.clear();
    showHeld (0.0f, {});
    carried.follow (view);
    showLinks();
}

void NebulaEditor::showHeld (float amount, juce::Colour c)
{
    for (auto* button : header.views())
        button->setHeld (button == held ? amount : 0.0f, c);
    fx.showHeld (held, amount, c);
}

void NebulaEditor::dropCarried()
{
    followCarried();   // the control under the last place of the mouse
    const LfoLinks::Link link { links.carry->lfo, links.under };
    endCarry();
    if (link.target != ModTarget::off)
        links.drop (link);
    showLinks();
}

const juce::Component* NebulaEditor::controlAt (const juce::Component& under, juce::Point<int> place)
{
    if (under.getHelpText().isNotEmpty())
        return &under;
    for (const auto* child : under.getChildren())
        if (child->isVisible() && child->getHelpText().isNotEmpty() && child->getBounds().contains (place))
            return child;
    return nullptr;
}

void NebulaEditor::showHintOf (const juce::Component* control)
{
    // In MAIN, only the LFOs' dots and arcs need a word, RANDOM, the names that lock, and TEXTURE, which moves more than itself.
    const auto* value = dynamic_cast<const ValueControl*> (control);
    const bool isQuiet = control != nullptr && main.isParentOf (control) && control != &main.random && dynamic_cast<const NameLock*> (control) == nullptr && (value == nullptr || ! (value->isOnLink() || value->modTarget() == ModTarget::texture));
    hoverHint = control != nullptr && ! isQuiet ? control->getHelpText() : juce::String {};
    updateHint();
}

// Between two controls the first one's hint stays for a moment, so that nothing blinks on the way.
void NebulaEditor::pointAt (const juce::Component* control)
{
    if (control != nullptr)
    {
        leftControl = 0.0;
        showHintOf (control);
    }
    else if (leftControl <= 0.0)
        leftControl = juce::Time::getMillisecondCounterHiRes();
}

void NebulaEditor::updateHint()
{
    if (header.isShowingOwnHint())
        hoverHint.clear();
    const bool isTyping = std::any_of (controls.begin(), controls.end(), [] (const auto* control) { return control->isTyping(); });
    const juce::String typingHint = isTyping ? "Enter sets the value, Escape keeps the old one" : "";
    for (const auto& hint : { carryHint, links.note(), menuHint, typingHint, hoverHint })
        if (hint.isNotEmpty())
            return header.showHint (hint);
    if (! header.isShowingOwnHint())
        header.showHint ({});
}

void NebulaEditor::showSound (float seconds)
{
    if (adv.isVisible())
        adv.advance (seconds);
    if (fx.isVisible())
        fx.advance (seconds);
}

void NebulaEditor::showLfos (float seconds)
{
    if (adv.isVisible())
        adv.advanceLfos (seconds);
    if (fx.isVisible())
        fx.advanceLfos (seconds);
}

void NebulaEditor::timerCallback()
{
    if (updates != nullptr && ! hasLooked && isShowing())   // hosts also make windows that nobody sees, to scan plugins
    {
        hasLooked = true;
        updates->look();
        showUpdates();
    }
    showLocks();
    showModulation();
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (leftControl > 0.0 && now - leftControl > 150.0)
    {
        leftControl = 0.0;
        showHintOf (nullptr);
    }
    header.about.twinkle (0.001 * now);
    const auto passed = static_cast<float> (0.001 * (now - std::exchange (lastTick, now)));
    if (links.carry.has_value() && juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::escapeKey))
        endCarry();
    for (auto* panel : { &adv.lfos(), &fx.lfos() })
        if (panel->isBankOpen() && juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::escapeKey))
            panel->showBank (false);
    if (held != nullptr)
    {
        const double part = (0.001 * now - heldSince) / secondsToSwitch;
        showHeld (static_cast<float> (juce::jmin (1.0, part)), link::colourOf (links.carry->lfo));
        if (part >= 1.0)
        {
            if (const auto* effect = dynamic_cast<const EffectPanel*> (held))
                fx.open (*effect);
            else
                showView (held == &header.main ? View::main : held == &header.adv ? View::adv : View::fx);
            followCarried();
        }
    }
    else
        showHeld (0.0f, {});
    if (! isGuest)
    {
        const auto shown = nebula.stage();
        followGuest (shown, juce::jmin (0.25f, passed));
        if (isAway)
            return;
        followLogo (nebula.isDrawn());
        followHand();
        showStage (shown);
    }
    followSwitches (juce::jmin (0.25f, passed));
    if (! isGuest)
        nameSky (juce::jmin (0.25f, passed));
    menu.advance (juce::jmin (0.05f, passed));
    header.settings.advance (juce::jmin (0.05f, passed));
    fx.fade (juce::jmin (0.05f, passed));
    main.random.advance (juce::jmin (0.05f, passed));
    if (fade.isMoving() || browserFade.isMoving() || aboutFade.isMoving())
    {
        fade.advance (juce::jmin (0.05f, passed));
        browserFade.advance (juce::jmin (0.05f, passed));
        aboutFade.advance (juce::jmin (0.05f, passed));
        applyFade();
    }
    if (now - lastPresetCheck > 150.0)
    {
        lastPresetCheck = now;
        if (about.isOpen())
            showSetup();
        if (! isGuest)
        {
            const auto today = skyTime();
            nebula.setSky (sky::hasColours (today));
            caption.setBreathing (sky::hasColours (today));
            nebula.setVisitors (sky::visitors (today));
        }
        showPreset();
    }
    showLfos (juce::jmin (0.25f, passed));
    // Half as often is enough for the other pictures.
    if (now - lastPicture < 28.0)
        return;
    showSound (juce::jmin (0.25f, static_cast<float> (0.001 * (now - std::exchange (lastPicture, now)))));
}

void NebulaEditor::resized()
{
    const float scale = static_cast<float> (getWidth()) / static_cast<float> (designWidth);
    for (auto* layer : std::initializer_list<juce::Component*> { &header, &main, &browser, &levels, &adv, &fx, &corners, &about, &carried, &menu, &veil })
        layer->setTransform (juce::AffineTransform::scale (scale));
    if (! isGuest)
        nebula.setBounds (getLocalBounds());
    placeGlass();
    processor.windowWidth = getWidth();
    resizeGuest();
}

void NebulaEditor::placeGlass()
{
    if (isAway)
        return;
    const float scale = static_cast<float> (getWidth()) / static_cast<float> (designWidth);
    const auto strip = (juce::Rectangle<float> { 0.0f, 78.0f, 1440.0f, 348.0f } * scale).toNearestInt();
    auto panels = adv.panels();
    const auto more = fx.panels();
    panels.insert (panels.end(), more.begin(), more.end());
    jassert (panels.size() <= static_cast<std::size_t> (Glass::mostPanels));
    for (auto& panel : panels)
        panel *= scale;
    nebula.setPlaces (strip, panels, AboutPanel::area.toFloat() * scale, panelCorner * scale);
}

void NebulaEditor::showView (View wanted)
{
    view = wanted;
    for (std::size_t i = 0; i < header.views().size(); ++i)
        header.views()[i]->setToggleState (static_cast<View> (i) == view, juce::dontSendNotification);
    fade.go (view);
    if (view != View::main)
        showBrowser (false);
    header.showPresets (view == View::main);
    if (! isSeen())
        fade.finish();
    applyFade();
}

void NebulaEditor::showBrowser (bool shouldShow, bool saving)
{
    if (shouldShow)
        browser.open (saving);
    else
        browser.close();
    header.setSaving (browser.isSaving());
    browserFade.go (shouldShow);
    if (! isSeen())
        browserFade.finish();
    applyFade();
}

void NebulaEditor::showAbout (bool shouldShow)
{
    if (shouldShow)
    {
        showSetup();
        showUpdates();
        about.open();
    }
    else
        about.close();
    header.about.setToggleState (shouldShow, juce::dontSendNotification);
    aboutFade.go (shouldShow);
    if (! isSeen())
        aboutFade.finish();
    applyFade();
    if (shouldShow && about.isShowing() && ! header.about.hasKeyboardFocus (false))
        about.grabKeyboardFocus();
}

// The keys that no control took.
bool NebulaEditor::keyPressed (const juce::KeyPress& key)
{
    if (key.isKeyCode (juce::KeyPress::tabKey))
    {
        usesTab = true;
        repaint();
    }
    if (! about.isOpen() || about.hasKeyboardFocus (true))
        return false;
    if (key == juce::KeyPress::escapeKey)
        showAbout (false);
    else if (key == juce::KeyPress::tabKey)
        about.grabKeyboardFocus();
    else
        return false;
    return true;
}

void NebulaEditor::mouseDown (const juce::MouseEvent& e)
{
    if (e.originalComponent == &menu)   // nothing under it was clicked
        return;
    for (auto* control : controls)   // most controls leave the keyboard where it is, so the field would stay open
        if (control->isTyping() && ! control->isTypedIn (*e.originalComponent))
            control->stopTyping();
    for (auto* panel : { &adv.lfos(), &fx.lfos() })
        panel->clickedOn (*e.originalComponent);
    if (std::exchange (usesTab, false))
        repaint();
}

void NebulaEditor::followLogo (bool canHold)
{
    const double seconds = header.about.secondsHeld();
    if (! isHolding && canHold && about.isOpen() && seconds >= 0.35)
    {
        isHolding = true;
        header.about.ignoreRelease();
        if (about.hasKeyboardFocus (true))
            juce::Component::unfocusAllComponents();
        aboutFade.go (false);
    }
    else if (isHolding && seconds <= 0.0)
    {
        isHolding = false;
        aboutFade.go (about.isOpen());
    }
    nebula.setHeld (isHolding && about.isOpen());
}

void NebulaEditor::followHand()
{
    const auto source = juce::Desktop::getInstance().getMainMouseSource();
    const auto place = getLocalPoint (nullptr, source.getScreenPosition());
    // Every part of the window that answers to the mouse is a component over this one.
    const bool isBare = ! processor.isBypassed() && view == View::main && ! fade.isMoving() && ! browser.isOpen() && ! about.isOpen() && ! menu.isVisible()
                        && isShowing() && source.getComponentUnderMouse() == this && getLocalBounds().toFloat().contains (place);
    const auto p = nebula.placeOf (place);
    const bool isInside = isBare && std::abs (p.y) < 0.5f;
    nebula.setHand ({ .isOver = isInside, .isDown = isInside && source.getCurrentModifiers().isLeftButtonDown(), .x = p.x, .y = p.y });
}

juce::Time NebulaEditor::skyTime() const { return juce::Time::getCurrentTime(); }

// Lets the shooting stars pass, and names what can be seen, each thing once per loading of the plugin.
void NebulaEditor::nameSky (float seconds)
{
    auto& opening = processor.nebulaOpening;
    const bool isMain = view == View::main && ! fade.isMoving() && ! browser.isOpen() && ! about.isOpen();
    const bool isWatched = isMain && isShowing() && getLocalBounds().contains (getMouseXYRelative());
    const auto today = skyTime();
    sky::Words words;
    const int stars = opening.stars;
    if (stars < std::exchange (starsSeen, stars))
    {
        starWait.passed();
        words = sky::wordsOfShower (today);
    }
    if (starWait.advance (seconds, isWatched && ! isMouseButtonDownAnywhere()) && stars > 0)
        nebula.sendStar();
    if (words.name == nullptr && isWatched && nebula.isDrawn())
        words = sky::wordsOf (today, nebula.stage().seen);
    if (words.name != nullptr && ! sky::hasColours (today) && ! caption.isSpeaking() && (opening.named >> words.number & 1u) == 0)
    {
        opening.named |= 1u << words.number;
        caption.say (words);
    }
    caption.advance (seconds);
}

void NebulaEditor::showStage (const visual::Stage& now)
{
    if (! now.running && ! stage.running)
        return;
    stage = now;
    if (stage.exploded && about.isOpen())
        showAbout (false);
    if (! stage.reachable && ! veil.isVisible() && hasKeyboardFocus (true) && ! header.about.hasKeyboardFocus (false))
        juce::Component::unfocusAllComponents();
    veil.setVisible (! stage.reachable);
    header.setOpacity (stage.controls, stage.logo);
    // The star rides the ellipse of the logo.
    const float x = -42.0f * std::sin (stage.starTurn), y = 13.0f * std::cos (stage.starTurn);
    header.about.moveStar (juce::Point { 0.906f * x + 0.3f * y, 0.954f * y - 0.423f * x } * stage.starAway);
    applyFade();
}

void NebulaEditor::followSwitches (float seconds)
{
    const auto glide = [seconds] (float& value, float goal, float time)
    {
        const float before = value;
        value += (goal - value) * (1.0f - std::exp (-seconds / time));
        if (std::abs (goal - value) < 0.002f)
            value = goal;
        return std::abs (value - before) > 0.0f;
    };
    if (glide (bypassed, processor.isBypassed() ? 1.0f : 0.0f, 0.06f))
        applyFade();
    sincePanic = juce::jmin (10.0f, sincePanic + seconds);
    corners.panic.setLight (juce::jmax (0.0f, 1.0f - sincePanic / 0.8f));
    // Out within a quarter of a second, and back in 1.6 s.
    const float back = 0.08f + 0.92f * smoothFade ((sincePanic - 0.25f) / 1.6f);
    glide (nebulaLight, sincePanic < 0.25f ? 0.05f : back, 0.04f);
    nebula.setLight (nebulaLight * (1.0f - 0.8f * bypassed), 0.75f * bypassed);
}

NebulaEditor::~NebulaEditor()
{
    if (guest != nullptr)
        endGuest();
    if (updates != nullptr)
        updates->removeChangeListener (this);
}

void NebulaEditor::useUpdates (UpdateCheck& check)
{
    if (updates != nullptr)
        updates->removeChangeListener (this);
    updates = &check;
    updates->addChangeListener (this);
    hasLooked = false;
}

void NebulaEditor::showUpdates()
{
    if (updates == nullptr)
        return;
    about.setLooksForVersions (updates->isOn());
    const auto version = updates->newerVersion();
    about.setNewVersion (version);
    header.about.setNews (version.isNotEmpty());
}

void NebulaEditor::showSetup() { about.setSetup (setupOf (processor, nebula.graphicsCard()), nebula.framesPerSecond()); }

void NebulaEditor::showLocks()
{
    if (const int now = processor.locks.version(); std::exchange (shownLocks, now) == now)
        return;
    for (auto* lock : nameLocks)
        lock->showState();
    main.random.setHelpText (processor.locks.isEmpty() ? "A new sound on every throw" : "A new sound, except what is locked");
}

void NebulaEditor::drawSound()
{
    constexpr std::size_t mostDraws = 50;
    const auto preset = processor.preset();
    if (! isRandomSound (preset))
        draws.clear();   // another preset was loaded since
    else if (draws.size() == mostDraws)
        draws.erase (draws.begin());
    const auto now = processor.capturePreset ({}, {});
    draws.push_back ({ now, preset });
    processor.loadPreset (randomSound (now, processor.locks, juce::Random::getSystemRandom()));
    showPreset();
    browser.follow();
}

void NebulaEditor::stepPreset (int step)
{
    if (step < 0 && ! draws.empty() && isRandomSound (processor.preset()))
    {
        const auto before = std::move (draws.back());
        draws.pop_back();
        processor.loadPreset (before.sound);
        processor.setPreset (before.preset);
        showPreset();
        return browser.follow();
    }
    library.refresh();
    const auto all = browser.steps();
    const auto current = processor.preset();
    const auto found = std::find_if (all.begin(), all.end(), [&] (const Preset& p) { return p.isSameAs (current); });
    const int count = static_cast<int> (all.size());
    const int from = found != all.end() ? static_cast<int> (found - all.begin()) : 0;   // Init, when it is not among them
    processor.loadPreset (all[static_cast<std::size_t> ((from + step + count) % count)]);
    showPreset();
    browser.follow();
}

void NebulaEditor::showPreset()
{
    const auto preset = processor.preset();
    header.setPreset (preset, ! isGuest && preset.name.isNotEmpty() && processor.differsFrom (preset));
    header.setGoesBack (! draws.empty() && isRandomSound (preset));
}

void NebulaEditor::applyFade()
{
    const auto show = [] (juce::Component& view, float amount)
    {
        view.setVisible (amount > 0.0f);
        view.setAlpha (amount);
    };
    const float glassShown = stage.controls * presence, all = glassShown * (1.0f - 0.72f * bypassed);   // the panels stay, what they show steps back
    show (corners, glassShown);
    show (main, all * fade.of (View::main) * browserFade.under());
    show (browser, all * fade.of (View::main) * browserFade.instead());
    browser.setInterceptsMouseClicks (browser.isOpen(), true);
    show (levels, all * fade.besideMain());
    show (adv, all * fade.of (View::adv));
    show (fx, all * fade.of (View::fx));
    header.setVisible (presence > 0.0f);
    header.setAlpha (presence);
    show (about, glassShown * aboutFade.over());
    about.setInterceptsMouseClicks (about.isOpen(), about.isOpen());   // not while it goes out
    if (isAway)
        return;
    std::vector<float> glass (adv.panels().size(), glassShown * fade.of (View::adv));
    glass.insert (glass.end(), fx.panels().size(), glassShown * fade.of (View::fx));
    glass.back() *= fx.modulationShown();
    nebula.setGlass (glass, glassShown * fade.of (View::adv));
    about.setSolid (nebula.isDrawn() ? juce::jmax (fade.of (View::adv), fade.of (View::fx)) : 1.0f);
    nebula.setCover (glassShown * aboutFade.over());
}

void NebulaEditor::setWindowPercent (int percent)
{
    const int width = fullWidth * percent / 100;
    setSize (width, width * designHeight / designWidth);
}

void NebulaEditor::setNebulaMode (NebulaMode mode)
{
    processor.nebulaMode = static_cast<int> (mode);
    nebula.setMode (mode);
}

void NebulaEditor::showSettings()
{
    MenuItems items { MenuItem::header ("WINDOW SIZE") };
    for (const int percent : windowPercents)
        items.push_back ({ .text = juce::String (percent) + " %", .action = [this, percent] { setWindowPercent (percent); }, .ticked = getWidth() == fullWidth * percent / 100 });
    items.push_back (MenuItem::line());
    const int rate = nebula.framesPerSecond();
    items.push_back (MenuItem::header (rate > 0 ? "NEBULA, " + juce::String (rate) + " FRAMES/S" : juce::String ("NEBULA")));
    const char* const modes[] { "Full", "Light", "Off" };
    for (int i = 0; i < 3; ++i)
        items.push_back ({ .text = modes[i], .action = [this, i] { setNebulaMode (static_cast<NebulaMode> (i)); }, .ticked = processor.nebulaMode == i });
    menu.openUnder (header.settings, std::move (items));
}

int NebulaEditor::getControlParameterIndex (juce::Component& component)
{
    if (const auto* control = dynamic_cast<ValueControl*> (&component))
        return control->parameter().getParameterIndex();
    for (auto* p : processor.getParameters())
        if (auto* named = dynamic_cast<juce::RangedAudioParameter*> (p); named != nullptr && named->getParameterID() == component.getComponentID())
            return p->getParameterIndex();
    return -1;
}

} // namespace nebula::ui
