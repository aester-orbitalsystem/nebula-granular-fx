#include "ModulationPanel.h"

#include "Formats.h"

namespace nebula::ui
{

ModulationPanel::Lfo::Lfo (NebulaProcessor& p, int number, LfoLinks& links, bool isWide)
    : shape (p, number), name (shape, number), bank (shape, number, isWide),
      targets (links, number - 1),
      rate ("RATE", p.parameter (id::lfo (number, "Rate")), inHz, panelKnob),
      depth ("DEPTH", p.parameter (id::lfo (number, "Depth")), inSignedPercent, centred (panelKnob)),
      lean ("LEAN", p.parameter (id::lfo (number, "Lean")), inSignedPercent, true),
      wild ("FLARE", p.parameter (id::lfo (number, "Wild")), inPercent),
      smooth ("SMOOTH", p.parameter (id::lfo (number, "Smooth")), inPercent),
      start ("START", p.parameter (id::lfo (number, "Phase")), inDegrees)
{
    rate.setSyncedParameter (p.parameter (id::lfo (number, "RateNote")));
    depth.setResetValue (1.0f);
}

ModulationPanel::ModulationPanel (NebulaProcessor& p, LfoLinks& l, bool isWide)
    : LockablePanel (p.locks, "MODULATION"), tabs (l), processor (p), links (l), wide (isWide), lfos { Lfo { p, 1, l, isWide }, Lfo { p, 2, l, isWide } }, list (l, isWide)
{
    if (! wide)
        addAndMakeVisible (tabs);
    addAndMakeVisible (display);
    display.onClick = [this] { showBank (! isBankOpen()); };
    for (auto* button : { &previous, &next })
        addAndMakeVisible (button);
    previous.setHelpText ("Previous shape");
    next.setHelpText ("Next shape");
    previous.onClick = [this] { chosen().shape.step (-1); };
    next.onClick = [this] { chosen().shape.step (1); };
    for (auto& lfo : lfos)
    {
        for (auto* control : lfo.settings())
            addChildComponent (control);
        for (auto* control : std::initializer_list<juce::Component*> { &lfo.name, &lfo.bank, &lfo.targets })
            addChildComponent (control);
        lfo.shape.onChange = [this] { showChosen(); };
        lfo.name.onClick = display.onClick;
        lfo.bank.onClose = [this] { showBank (false); };
        lfo.bank.onHover = [&lfo] (std::optional<LfoShape> s) { lfo.name.preview (s); };
        lfo.targets.onClick = [this] { showList (part != Part::list); };
    }
    addChildComponent (list);
    list.onClose = [this] { showList (false); };
    tabs.onChange = [this]
    {
        showChosen();
        juce::NullCheckedInvocation::invoke (onChoose, tabs.chosen());
    };
    showChosen();
}

void ModulationPanel::showChosen()
{
    // In ADV the list needs the place of the light too.
    const bool showsLight = wide || part != Part::list;
    for (int i = 0; i < numLfos; ++i)
    {
        auto& lfo = lfos[static_cast<std::size_t> (i)];
        const bool isHere = i == tabs.chosen(), hasSettings = isHere && part == Part::settings, lives = isLiving (lfo.shape.shape());
        for (auto* control : lfo.settings())
            control->setVisible (hasSettings && control != (lives ? &lfo.lean : &lfo.wild));
        lfo.name.setVisible (isHere && showsLight);
        lfo.name.setOpen (part == Part::bank);
        lfo.targets.setVisible (isHere && showsLight);
        lfo.bank.setVisible (isHere && part == Part::bank);
        lfo.bank.repaint();
        lfo.name.repaint();
    }
    display.setVisible (showsLight);
    display.setHelpText (part == Part::bank ? "Click to go back to the settings" : "Click to see every shape");
    previous.setVisible (showsLight);
    next.setVisible (showsLight);
    list.setVisible (part == Part::list);
    list.setLfo (tabs.chosen());
    repaint();
}

void ModulationPanel::show (Part wanted)
{
    part = wanted;
    showChosen();
}

void ModulationPanel::showList (bool shouldShow)
{
    if (shouldShow || part == Part::list)
        show (shouldShow ? Part::list : Part::settings);
}

void ModulationPanel::showBank (bool shouldShow)
{
    if (shouldShow || part == Part::bank)
        show (shouldShow ? Part::bank : Part::settings);
}

void ModulationPanel::clickedOn (const juce::Component& c)
{
    if (isBankOpen() && &c != this && ! isParentOf (&c) && ! tabs.isParentOf (&c))
        showBank (false);
}

void ModulationPanel::showLinks()
{
    for (auto& lfo : lfos)
        lfo.targets.showCount();
    if (list.isVisible())
        list.showLinks();
}

void ModulationPanel::advance (const AlgorithmNow& now, float seconds)
{
    if (! display.isVisible())
        return;
    const auto index = static_cast<std::size_t> (tabs.chosen());
    auto lfo = processor.settings().lfos[index];
    display.advance (lfo, tabs.chosen(), static_cast<double> (now.lfoTurns[index]) + now.lfoCycles[index], ! links.targetsOf (tabs.chosen()).empty(), seconds);
    if (isBankOpen())
        chosen().bank.advance (seconds);
}

void ModulationPanel::setSynced (bool synced)
{
    for (auto& lfo : lfos)
        lfo.rate.setSynced (synced);
}

void ModulationPanel::resized()
{
    tabs.setBounds (getWidth() - grid::padding - 176, grid::padding, 176, grid::boxHeight);
    const int right = getWidth() - grid::padding;
    const auto stage = wide ? juce::Rectangle<int> { 356, 56, getWidth() - 357, 199 } : juce::Rectangle<int> { 1, 56, getWidth() - 2, 134 };
    const auto onTop = [&] (int x, int width) { return juce::Rectangle<int> { x, stage.getY() + 4, width, 30 }; };
    // The light goes to the panel's edges. What stands on it keeps the padding.
    const int first = (wide ? stage.getX() : grid::padding) - 9;
    display.setBounds (stage.withTrimmedTop (6));
    previous.setBounds (onTop (first, 24));
    next.setBounds (onTop (first + 120, 24));
    list.setBounds (wide ? juce::Rectangle<int> { 0, 44, 344, getHeight() - 44 } : getLocalBounds().withTrimmedTop (66));
    // The knobs and the bars stand where ALGORITHM has its first three knobs.
    constexpr int apart = 96, barsX = grid::padding + 2 * apart;
    const int middle = getHeight() - grid::ringFromBottom + grid::ring / 2;
    for (auto& lfo : lfos)
    {
        lfo.name.setBounds (onTop (first + 22, 98));
        lfo.targets.setBounds (onTop (right + 4 - 108, 108));
        lfo.bank.setBounds (wide ? juce::Rectangle<int> { grid::padding, 62, 328, 177 } : juce::Rectangle<int> { grid::padding, 192, right + 4 - grid::padding, 123 });
        placeKnob (*this, lfo.rate, grid::padding);
        placeKnob (*this, lfo.depth, grid::padding + apart);
        const juce::Rectangle<int> bars { barsX, middle - 50, (wide ? 344 : right) - barsX, 32 };
        lfo.lean.setBounds (bars);
        lfo.wild.setBounds (bars);
        lfo.smooth.setBounds (bars.translated (0, 34));
        lfo.start.setBounds (bars.translated (0, 68));
    }
}

void ModulationPanel::paint (juce::Graphics& g) { LockablePanel::paint (g); }

} // namespace nebula::ui
