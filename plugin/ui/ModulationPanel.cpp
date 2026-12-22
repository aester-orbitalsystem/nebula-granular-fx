#include "ModulationPanel.h"

#include "Formats.h"

namespace nebula::ui
{

ModulationPanel::Lfo::Lfo (NebulaProcessor& p, int number, MenuLook& menuLook, LfoLinks& links)
    : shape ("SHAPE", p.parameter (id::lfo (number, "Shape")), menuLook),
      targets (links, number - 1),
      rate ("RATE", p.parameter (id::lfo (number, "Rate")), inHz, panelKnob),
      depth ("DEPTH", p.parameter (id::lfo (number, "Depth")), inSignedPercent, centred (panelKnob)),
      phase ("PHASE", p.parameter (id::lfo (number, "Phase")), inDegrees, panelKnob)
{
    rate.setSyncedParameter (p.parameter (id::lfo (number, "RateNote")));
    depth.setResetValue (1.0f);
}

ModulationPanel::ModulationPanel (NebulaProcessor& p, MenuLook& menuLook, LfoLinks& l, bool isWide)
    : tabs (l), links (l), wide (isWide), lfos { Lfo { p, 1, menuLook, l }, Lfo { p, 2, menuLook, l } }, list (l, isWide)
{
    setTitle ("MODULATION");
    if (! wide)
        addAndMakeVisible (tabs);
    addChildComponent (list);
    for (auto& lfo : lfos)
    {
        for (auto* part : lfo.parts())
            addChildComponent (part);
        lfo.shape.onChange = lfo.depth.onChange = lfo.phase.onChange = [this] { repaint(); };
        lfo.targets.onClick = [this] { showList (! list.isVisible()); };
    }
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
    for (int i = 0; i < numLfos; ++i)
        for (auto* part : lfos[static_cast<std::size_t> (i)].parts())
            part->setVisible (i == tabs.chosen() && (wide || ! list.isVisible()));
    list.setLfo (tabs.chosen());
    repaint();
}

void ModulationPanel::showList (bool shouldShow)
{
    list.setVisible (shouldShow);
    showChosen();
}

void ModulationPanel::showLinks()
{
    std::array<bool, numLfos> moving {};
    for (int i = 0; i < numLfos; ++i)
    {
        moving[static_cast<std::size_t> (i)] = ! links.targetsOf (i).empty();
        lfos[static_cast<std::size_t> (i)].targets.showCount();
    }
    if (std::exchange (isMoving, moving) != moving)
        repaint();
    if (list.isVisible())
        list.showLinks();
}

void ModulationPanel::showCycles (const std::array<float, numLfos>& now)
{
    const auto shown = static_cast<std::size_t> (tabs.chosen());
    const bool isSame = std::abs (cycles[shown] - now[shown]) < 0.002f;
    cycles = now;
    if (! isSame && ! list.isVisible())
        repaint (curveArea().expanded (6.0f).getSmallestIntegerContainer());
}

void ModulationPanel::setSynced (bool synced)
{
    for (auto& lfo : lfos)
        lfo.rate.setSynced (synced);
}

juce::Rectangle<float> ModulationPanel::curveArea() const
{
    return wide ? juce::Rectangle<float> { 348.0f, 92.0f, 276.0f, 120.0f } : pictureArea (*this, true);
}

void ModulationPanel::resized()
{
    if (wide)
    {
        list.setBounds (getLocalBounds().withTrimmedLeft (320).withTrimmedTop (70));
        for (auto& lfo : lfos)
        {
            lfo.shape.setBounds (28, 78, 134, 34);
            lfo.targets.setBounds (172, 78, 134, 34);
            placeKnobs (*this, { &lfo.rate, &lfo.depth, &lfo.phase }, 334);
        }
        return;
    }
    tabs.setBounds (getWidth() - 212, 17, 184, 34);
    list.setBounds (getLocalBounds().withTrimmedTop (66));
    for (auto& lfo : lfos)
    {
        placeSideBox (*this, lfo.shape, 1);
        placeSideBox (*this, lfo.targets, 2);
        placeKnobs (*this, { &lfo.rate, &lfo.depth, &lfo.phase });
    }
}

void ModulationPanel::paint (juce::Graphics& g)
{
    drawPanel (g, *this);
    if (list.isVisible() && ! wide)
        return;
    const auto& chosen = lfos[static_cast<std::size_t> (tabs.chosen())];
    drawBoxName (g, chosen.shape);
    drawBoxName (g, chosen.targets);
    if (list.isVisible())
        return;
    const auto area = curveArea();
    g.setColour (colour::line);
    g.fillRect (area.withSizeKeepingCentre (area.getWidth(), 1.0f));
    drawCurve (g, 1 - tabs.chosen(), false);
    drawCurve (g, tabs.chosen(), true);
}

// Two cycles, as the engine computes them. An LFO that moves nothing is dimmed.
void ModulationPanel::drawCurve (juce::Graphics& g, int index, bool inFront) const
{
    const auto& lfo = lfos[static_cast<std::size_t> (index)];
    const auto area = curveArea();
    const auto shape = static_cast<LfoShape> (juce::roundToInt (lfo.shape.value()));
    const float depth = 2.0f * lfo.depth.proportion() - 1.0f;
    juce::Path curve;
    const int points = juce::roundToInt (area.getWidth());
    for (int i = 0; i <= points; ++i)
    {
        const float x = static_cast<float> (i) / static_cast<float> (points);
        const juce::Point at { area.getX() + x * area.getWidth(),
                               area.getCentreY() - 0.48f * area.getHeight() * depth * lfoValue (shape, 2.0 * x + lfo.phase.proportion()) };
        i == 0 ? curve.startNewSubPath (at) : curve.lineTo (at);
    }
    const bool isOff = ! isMoving[static_cast<std::size_t> (index)];
    if (isOff && ! inFront)
        return;
    g.setColour (link::colourOf (index).withAlpha (inFront ? (isOff ? 0.4f : 1.0f) : 0.28f));
    g.strokePath (curve, juce::PathStrokeType { inFront ? 2.0f : 1.5f, juce::PathStrokeType::curved });
    if (! inFront)
        return;
    const float now = cycles[static_cast<std::size_t> (index)];
    g.setColour (colour::ink.withAlpha (isOff ? 0.4f : 1.0f));
    g.fillEllipse (juce::Rectangle<float> { 8.0f, 8.0f }.withCentre ({ area.getX() + 0.5f * now * area.getWidth(),
                                                                       area.getCentreY() - 0.48f * area.getHeight() * depth * lfoValue (shape, now + lfo.phase.proportion()) }));
}

} // namespace nebula::ui
