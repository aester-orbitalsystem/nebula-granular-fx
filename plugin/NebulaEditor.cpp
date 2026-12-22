#include "NebulaEditor.h"

namespace nebula::ui
{

namespace
{
constexpr int smallestWidth = designWidth / 2;
constexpr int largestWidth = designWidth * 2;
constexpr int fullWidth = 1080;   // the window at 100 %
constexpr int windowPercents[] { 75, 100, 125, 150 };
constexpr int nebulaItems = 1000;   // menu items from here on set the nebula's quality

// The full size, unless the screen is too small for it.
int firstWidth()
{
    const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    const int available = display != nullptr ? display->userBounds.getWidth() : fullWidth;
    return available >= fullWidth + 100 ? fullWidth : fullWidth * 3 / 4;
}
}

NebulaEditor::NebulaEditor (NebulaProcessor& p, const juce::File& presetsFolder)
    : AudioProcessorEditor (p), processor (p), nebula (p.visualFeed(), p.nebulaOpening), header (p), main (p), library (presetsFolder), browser (p, library), adv (p, menuLook),
      sync (p.parameter (id::sync), [this] (float on)
      {
          main.setSynced (on >= 0.5f);
          adv.setSynced (on >= 0.5f);
      })
{
    setOpaque (true);
    addAndMakeVisible (content);
    addAndMakeVisible (nebula);
    content.setInterceptsMouseClicks (false, true);
    content.setBounds (0, 0, designWidth, designHeight);
    content.addAndMakeVisible (header);
    nebula.addAndMakeVisible (main);
    nebula.addChildComponent (browser);
    nebula.addChildComponent (adv);
    for (auto* view : std::initializer_list<juce::Component*> { &main, &browser, &adv })
    {
        view->setInterceptsMouseClicks (false, true);
        view->setBounds (content.getLocalBounds());
    }
    header.setBounds (content.getLocalBounds().removeFromTop (76));
    header.main.onClick = [this]
    {
        showBrowser (false);
        showAdv (false);
    };
    header.preset.onClick = [this] { showBrowser (! browser.isOpen()); };
    header.save.onClick = [this] { showBrowser (! browser.isSaving(), true); };
    header.previous.onClick = [this] { stepPreset (-1); };
    header.next.onClick = [this] { stepPreset (1); };
    browser.onChange = [this]
    {
        header.setSaving (browser.isSaving());
        showPreset();
    };
    browser.onClose = [this] { showBrowser (false); };
    showPreset();
    header.adv.onClick = [this] { showAdv (true); };
    adv.addMouseListener (&hover, true);
    menuLook.onHint = [this] (const juce::String& hint)
    {
        menuHint = hint;
        updateHint();
    };
    header.settings.onClick = [this] { showSettings(); };
    showAdv (false);
    nebula.setMode (static_cast<NebulaMode> (processor.nebulaMode.load()));
    sync.sendInitialUpdate();

    const int saved = processor.windowWidth;
    const int width = saved > 0 ? juce::jlimit (smallestWidth, largestWidth, saved) : firstWidth();
    setResizable (true, false);
    setResizeLimits (smallestWidth, smallestWidth / 2, largestWidth, largestWidth / 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (designWidth) / designHeight);
    setSize (width, width * designHeight / designWidth);
    startTimerHz (60);
}

void NebulaEditor::showModulation()
{
    MovedTargets moved {};
    for (int i = 1; i <= 2; ++i)
        if (processor.parameter (id::lfo (i, "Depth")).getValue() != 0.5f)
        {
            const auto& target = processor.parameter (id::lfo (i, "Target"));
            moved[static_cast<std::size_t> (juce::roundToInt (target.convertFrom0to1 (target.getValue())))] = true;
        }
    const auto modulation = processor.visualFeed().modulation();
    main.showModulation (modulation, moved);
    adv.showModulation (modulation, moved);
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
    hoverHint = control != nullptr ? control->getHelpText() : juce::String {};
    updateHint();
}

void NebulaEditor::updateHint() { header.showHint (menuHint.isNotEmpty() ? menuHint : hoverHint); }

void NebulaEditor::showSound (float seconds)
{
    if (adv.isVisible())
        adv.advance (seconds);
}

void NebulaEditor::timerCallback()
{
    showModulation();
    const double now = juce::Time::getMillisecondCounterHiRes();
    const auto passed = static_cast<float> (0.001 * (now - std::exchange (lastTick, now)));
    if (fade.isMoving() || browserFade.isMoving())
    {
        fade.advance (juce::jmin (0.05f, passed));
        browserFade.advance (juce::jmin (0.05f, passed));
        applyFade();
    }
    if (now - lastPresetCheck > 150.0)
    {
        lastPresetCheck = now;
        showPreset();
    }
    // Half as often is enough for the pictures.
    if (now - lastPicture < 28.0)
        return;
    showSound (juce::jmin (0.25f, static_cast<float> (0.001 * (now - std::exchange (lastPicture, now)))));
}

void NebulaEditor::resized()
{
    const float scale = static_cast<float> (getWidth()) / static_cast<float> (designWidth);
    content.setTransform (juce::AffineTransform::scale (scale));
    const auto strip = (juce::Rectangle<float> { 0.0f, 78.0f, 1440.0f, 348.0f } * scale).toNearestInt();
    auto panels = adv.panels();
    for (auto& panel : panels)
        panel *= scale;
    for (auto* view : std::initializer_list<juce::Component*> { &main, &browser, &adv })
        view->setTransform (juce::AffineTransform::scale (scale).translated (0.0f, static_cast<float> (-strip.getY())));
    nebula.setPlaces (strip, getLocalBounds().withTop (strip.getY()), panels, panelCorner * scale);
    processor.windowWidth = getWidth();
}

void NebulaEditor::showAdv (bool shouldShowAdv)
{
    header.main.setToggleState (! shouldShowAdv, juce::dontSendNotification);
    header.adv.setToggleState (shouldShowAdv, juce::dontSendNotification);
    fade.go (shouldShowAdv);
    if (shouldShowAdv)
        showBrowser (false);
    header.showPresets (! shouldShowAdv);
    if (! isShowing())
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
    if (! isShowing())
        browserFade.finish();
    applyFade();
}

void NebulaEditor::stepPreset (int step)
{
    library.refresh();
    const auto& all = library.presets();
    const auto current = processor.preset();
    const auto* found = library.find (current);
    const int count = static_cast<int> (all.size());
    const int from = found != nullptr ? static_cast<int> (found - all.data()) : step > 0 ? -1 : 0;
    processor.loadPreset (all[static_cast<std::size_t> ((from + step + count) % count)]);
    showPreset();
    browser.follow();
}

void NebulaEditor::showPreset()
{
    const auto preset = processor.preset();
    header.setPreset (preset.name, preset.artist, preset.name.isNotEmpty() && processor.differsFrom (preset));
}

void NebulaEditor::applyFade()
{
    const auto show = [] (juce::Component& view, float amount)
    {
        view.setVisible (amount > 0.0f);
        view.setAlpha (amount);
    };
    show (main, fade.main() * browserFade.main());
    show (browser, fade.main() * browserFade.adv());
    adv.setVisible (fade.adv() > 0.0f);
    adv.setAlpha (fade.adv());
    nebula.setGlass (fade.adv());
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
    juce::PopupMenu menu;
    menu.setLookAndFeel (&menuLook);
    menu.addSectionHeader ("Window size");
    for (const int percent : windowPercents)
        menu.addItem (percent, juce::String (percent) + " %", true, getWidth() == fullWidth * percent / 100);
    const int rate = nebula.framesPerSecond();
    menu.addSectionHeader (rate > 0 ? "Nebula (" + juce::String (rate) + " frames/s)" : juce::String ("Nebula"));
    const char* const modes[] { "Full", "Light", "Off" };
    for (int i = 0; i < 3; ++i)
        menu.addItem (nebulaItems + i, modes[i], true, processor.nebulaMode == i);
    menu.showMenuAsync (juce::PopupMenu::Options {}.withTargetComponent (header.settings),
                        [safe = juce::Component::SafePointer<NebulaEditor> { this }] (int item)
                        {
                            if (safe == nullptr || item == 0)
                                return;
                            if (item >= nebulaItems)
                                safe->setNebulaMode (static_cast<NebulaMode> (item - nebulaItems));
                            else
                                safe->setWindowPercent (item);
                        });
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
