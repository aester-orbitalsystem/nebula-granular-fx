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

NebulaEditor::NebulaEditor (NebulaProcessor& p)
    : AudioProcessorEditor (p), processor (p), nebula (p.visualFeed()), header (p), main (p), adv (p, menuLook),
      sync (p.parameter (id::sync), [this] (float on)
      {
          main.setSynced (on >= 0.5f);
          adv.setSynced (on >= 0.5f);
      })
{
    setOpaque (true);
    addAndMakeVisible (content);
    addAndMakeVisible (nebula);   // in ADV it covers MAIN
    content.setInterceptsMouseClicks (false, true);
    content.setBounds (0, 0, designWidth, designHeight);
    content.addAndMakeVisible (header);
    content.addAndMakeVisible (main);
    nebula.addChildComponent (adv);
    for (auto* view : std::initializer_list<juce::Component*> { &main, &adv })
    {
        view->setInterceptsMouseClicks (false, true);
        view->setBounds (content.getLocalBounds());
    }
    header.setBounds (content.getLocalBounds().removeFromTop (76));
    header.main.onClick = [this] { showAdv (false); };
    header.adv.onClick = [this] { showAdv (true); };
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

void NebulaEditor::showSound (float seconds)
{
    if (adv.isVisible())
        adv.advance (seconds);
}

void NebulaEditor::timerCallback()
{
    showModulation();
    nebula.update();
    if (adv.isVisible() && adv.getAlpha() < 1.0f)
        adv.setAlpha (juce::jmin (1.0f, adv.getAlpha() + 0.07f));
    if (main.isVisible() && main.getAlpha() < 1.0f && nebula.isStrip())
        main.setAlpha (juce::jmin (1.0f, main.getAlpha() + 0.1f));
    // Half as often is enough for the pictures.
    const double now = juce::Time::getMillisecondCounterHiRes();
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
    adv.setTransform (juce::AffineTransform::scale (scale).translated (0.0f, static_cast<float> (-strip.getY())));
    nebula.setPlaces (strip, getLocalBounds().withTop (strip.getY()), panels, panelCorner * scale);
    processor.windowWidth = getWidth();
}

void NebulaEditor::showAdv (bool shouldShowAdv)
{
    header.main.setToggleState (! shouldShowAdv, juce::dontSendNotification);
    header.adv.setToggleState (shouldShowAdv, juce::dontSendNotification);
    main.setVisible (! shouldShowAdv);
    nebula.setBehindPanels (shouldShowAdv);
    adv.setVisible (shouldShowAdv);
    // The panels fade in while the nebula opens up behind them. MAIN's controls do once it has closed.
    adv.setAlpha (nebula.isDrawing() ? 0.0f : 1.0f);
    main.setAlpha (nebula.isDrawing() && ! nebula.isStrip() ? 0.0f : 1.0f);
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
