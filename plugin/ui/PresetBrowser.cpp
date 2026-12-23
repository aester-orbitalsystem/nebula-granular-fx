#include "PresetBrowser.h"

#include "NebulaProcessor.h"
#include "Panel.h"

namespace nebula::ui
{

namespace
{
constexpr int columnRows = 6;
constexpr int columnCount = 5;
constexpr float scrollSpeed = 260.0f;   // pixels for a full unit of the wheel
const juce::Rectangle<int> panelArea { 92, 430, 1256, 268 };
}

class NameList::Name final : public juce::Button
{
public:
    explicit Name (const Entry& e) : Button (e.name), chosen (e.chosen)
    {
        setTitle (e.name);
        setComponentID ("preset:" + e.name);
        setMouseClickGrabsKeyboardFocus (false);
        onClick = e.onClick;
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool) override
    {
        const auto area = getLocalBounds().toFloat();
        if (chosen || highlighted)
        {
            g.setColour (colour::accentFill.withMultipliedAlpha (chosen ? 1.0f : 0.5f));
            g.fillRoundedRectangle (area, 6.0f);
        }
        g.setColour (colour::ink);
        g.setFont (textFont (15.0f, 0.04f));
        g.drawText (getName(), area.withTrimmedLeft (14.0f).withTrimmedRight (8.0f), juce::Justification::centredLeft, true);
        drawFocus (g, *this, area, 6.0f);
    }

    const bool chosen;
};

NameList::NameList()
{
    window.setInterceptsMouseClicks (false, true);
    addAndMakeVisible (window);
}

NameList::~NameList() = default;

int NameList::rowsHeight() const
{
    std::size_t most = 0;
    for (const auto& column : columns)
        most = std::max (most, column.entries.size());
    return static_cast<int> (most) * spacing.rowPitch;
}

void NameList::setColumns (std::vector<Column> newColumns, Spacing newSpacing, bool showChosen)
{
    columns = std::move (newColumns);
    spacing = newSpacing;
    names.clear();
    float place = scrolled;
    for (const auto& column : columns)
        for (std::size_t row = 0; row < column.entries.size(); ++row)
        {
            window.addAndMakeVisible (names.add (new Name (column.entries[row])));
            const int top = static_cast<int> (row) * spacing.rowPitch;
            const int height = getHeight() - spacing.labelHeight;
            if (showChosen && column.entries[row].chosen)
                place = static_cast<float> (juce::jlimit (juce::jmax (0, top + spacing.rowPitch - height), top, juce::roundToInt (scrolled)));
        }
    scrollTo (place);
    repaint();
}

void NameList::resized() { scrollTo (scrolled); }

void NameList::scrollTo (float place)
{
    window.setBounds (getLocalBounds().withTrimmedTop (spacing.labelHeight));
    scrolled = juce::jlimit (0.0f, static_cast<float> (juce::jmax (0, rowsHeight() - window.getHeight())), place);
    int index = 0;
    for (std::size_t c = 0; c < columns.size(); ++c)
        for (std::size_t row = 0; row < columns[c].entries.size(); ++row)
            names[index++]->setBounds (static_cast<int> (c) * spacing.columnPitch, static_cast<int> (row) * spacing.rowPitch - juce::roundToInt (scrolled),
                                       spacing.columnWidth, spacing.rowHeight);
    repaint();
}

void NameList::paint (juce::Graphics& g)
{
    for (std::size_t c = 0; c < columns.size(); ++c)
        drawText (g, columns[c].label.toUpperCase(), textFont (15.0f, 0.1f), colour::muted,
                  juce::Rectangle<int> { static_cast<int> (c) * spacing.columnPitch + 14, 0, spacing.columnWidth, spacing.labelHeight }.toFloat().withTrimmedBottom (4.0f),
                  juce::Justification::centredLeft);
    const auto all = static_cast<float> (rowsHeight()), seen = static_cast<float> (window.getHeight());
    if (all <= seen)
        return;
    g.setColour (colour::strongLine);
    g.fillRoundedRectangle (static_cast<float> (getWidth()) - 4.0f, static_cast<float> (spacing.labelHeight) + seen * scrolled / all, 4.0f, seen * seen / all, 2.0f);
}

void NameList::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    scrollTo (scrolled - (wheel.isReversed ? -1.0f : 1.0f) * wheel.deltaY * scrollSpeed);
}

PresetBrowser::Field::Field (const juce::String& title)
{
    setTitle (title);
    setComponentID ("preset" + title);
    setFont (textFont (16.0f));
    setIndents (14, 0);
    setBorder ({});
    setJustification (juce::Justification::centredLeft);
    setInputRestrictions (60);
    setSelectAllWhenFocused (true);
    for (const int id : { backgroundColourId, outlineColourId, focusedOutlineColourId, shadowColourId })
        setColour (id, juce::Colours::transparentBlack);
    setColour (textColourId, colour::ink);
    setColour (highlightedTextColourId, colour::ink);
    setColour (highlightColourId, colour::accent.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId, colour::ink);
}

PresetBrowser::PresetBrowser (NebulaProcessor& p, PresetLibrary& l) : processor (p), library (l)
{
    for (auto* c : std::initializer_list<juce::Component*> { &factory, &artists, &presets, &show })
        addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &cancel, &confirm, &name, &by })
        addChildComponent (c);
    show.setComponentID ("showInFolder");
    confirm.setComponentID ("confirmSave");
    cancel.setComponentID ("cancelSave");
    factory.setBounds (112, 450, 190, 32);
    artists.setBounds (112, 522, 198, 168);
    name.setBounds (724, 510, 592, 40);
    by.setBounds (724, 590, 592, 40);
    cancel.setBounds (1098, 648, 110, 36);
    confirm.setBounds (1218, 648, 98, 36);

    show.onClick = [this] { showInFolder(); };
    cancel.onClick = [this] { setSaving (false); };
    confirm.onClick = [this] { savePreset(); };
    for (auto* field : { &name, &by })
    {
        field->onTextChange = [this] { checkForm(); };
        field->onReturnKey = [this] { savePreset(); };
        field->onEscapeKey = [this] { setSaving (false); };
    }
}

void PresetBrowser::open (bool shouldSave)
{
    library.refresh();
    const bool wasOpen = std::exchange (opened, true);
    const auto current = processor.preset();
    if (shouldSave)
    {
        const bool own = ! current.isFactory();   // also false before any preset is loaded
        name.setText (own ? current.name : juce::String {}, false);
        by.setText (own ? current.artist : library.lastArtist(), false);
        artist = by.getText();
    }
    else if (! wasOpen)
        artist = current.artist;
    setSaving (shouldSave);
}

void PresetBrowser::close()
{
    if (! std::exchange (opened, false))
        return;
    setSaving (false);
}

void PresetBrowser::follow()
{
    if (! opened)
        return;
    artist = processor.preset().artist;
    rebuild (true);
}

void PresetBrowser::setSaving (bool shouldSave)
{
    saving = shouldSave;
    for (auto* c : std::initializer_list<juce::Component*> { &cancel, &confirm, &name, &by })
        c->setVisible (saving);
    if (saving)
        startTyping();
    else if (hasKeyboardFocus (true))
        unfocusAllComponents();   // so that the host gets its keys back
    rebuild (true);
    checkForm();
    juce::NullCheckedInvocation::invoke (onChange);
}

void PresetBrowser::startTyping()
{
    if (saving && isShowing())
        name.grabKeyboardFocus();
}

void PresetBrowser::showArtist (const juce::String& newArtist)
{
    artist = newArtist;
    rebuild (true);
}

void PresetBrowser::rebuild (bool showChosen)
{
    // Rebuilding removes the name that was clicked, so its click acts a moment later.
    const auto later = [this] (std::function<void()> action)
    {
        return [this, action]
        {
            clicked = action;
            triggerAsyncUpdate();
        };
    };

    if (artist.isNotEmpty() && std::none_of (library.presets().begin(), library.presets().end(), [&] (const Preset& p) { return p.artist.equalsIgnoreCase (artist); }))
        artist = {};
    factory.setColumns ({ { {}, { { "FACTORY", artist.isEmpty(), later ([this] { showArtist ({}); }) } } } }, { 0, 190, 190, 32, 32 }, false);

    NameList::Column people;
    std::vector<NameList::Column> columns;
    std::vector<NameList::Entry> flat;
    const auto current = processor.preset();
    for (const auto& preset : library.presets())
    {
        if (! preset.isFactory() && (people.entries.empty() || ! people.entries.back().name.equalsIgnoreCase (preset.artist)))
            people.entries.push_back ({ preset.artist, preset.artist.equalsIgnoreCase (artist), later ([this, who = preset.artist] { showArtist (who); }) });
        if (! preset.artist.equalsIgnoreCase (artist))
            continue;
        NameList::Entry entry { preset.name, preset.isSameAs (current), later ([this, preset]
        {
            processor.loadPreset (preset);
            rebuild (false);
            juce::NullCheckedInvocation::invoke (onChange);
        }) };
        if (preset.isFactory() && ! saving)
        {
            if (columns.empty() || columns.back().label != preset.group)
                columns.push_back ({ preset.group, {} });
            columns.back().entries.push_back (std::move (entry));
        }
        else
            flat.push_back (std::move (entry));
    }
    artists.setColumns ({ people }, { 0, 190, 190, 34, 32 }, showChosen);

    if (saving)
    {
        presets.setBounds (338, 448, 338, 180);
        presets.setColumns ({ { {}, std::move (flat) } }, { 0, 330, 330, 30, 30 }, showChosen);
        show.setBounds (338, 648, 170, 36);
    }
    else
    {
        if (! artist.isEmpty())
        {
            const std::size_t perColumn = std::max<std::size_t> (columnRows, (flat.size() + columnCount - 1) / columnCount);
            for (std::size_t i = 0; i < flat.size(); ++i)
            {
                if (i % perColumn == 0)
                    columns.emplace_back();
                columns.back().entries.push_back (std::move (flat[i]));
            }
        }
        presets.setBounds (338, 448, 1000, artist.isEmpty() ? 196 : 180);
        presets.setColumns (std::move (columns), artist.isEmpty() ? NameList::Spacing { 28, 200, 192, 28, 28 } : NameList::Spacing { 0, 200, 192, 30, 30 }, showChosen);
        show.setBounds (1158, 652, 170, 36);
    }
    repaint();
}

void PresetBrowser::handleAsyncUpdate()
{
    if (const auto action = std::exchange (clicked, nullptr); action != nullptr)
        action();
}

void PresetBrowser::checkForm()
{
    const bool complete = name.getText().trim().isNotEmpty() && by.getText().trim().isNotEmpty();
    const bool replaces = complete && library.fileFor (name.getText(), by.getText()).existsAsFile();
    confirm.setEnabled (complete);
    confirm.setButtonText (replaces ? "REPLACE" : "SAVE");
    message = replaces ? "This preset already exists" : "";
    repaint();
}

void PresetBrowser::savePreset()
{
    if (! confirm.isEnabled())
        return;
    auto preset = processor.capturePreset (name.getText(), by.getText());
    if (const auto saved = library.save (preset); saved.failed())
    {
        message = "Could not write the file";
        repaint();
        return;
    }
    processor.setPreset (preset);
    artist = preset.artist;
    setSaving (false);
}

void PresetBrowser::showInFolder()
{
    library.refresh();
    if (const auto* current = library.find (processor.preset()); current != nullptr && current->file.existsAsFile())
        return reveal (current->file);
    library.artistsFolder().createDirectory();
    reveal (library.artistsFolder());
}

void PresetBrowser::mouseDown (const juce::MouseEvent& e)
{
    if (! saving && ! panelArea.contains (e.getPosition()))
        juce::NullCheckedInvocation::invoke (onClose);
}

bool PresetBrowser::keyPressed (const juce::KeyPress& key)
{
    if (! key.isKeyCode (juce::KeyPress::escapeKey))
        return false;
    juce::NullCheckedInvocation::invoke (onClose);
    return true;
}

void PresetBrowser::paint (juce::Graphics& g)
{
    const auto area = panelArea.toFloat();
    g.setColour (colour::glass);
    g.fillRoundedRectangle (area, panelCorner);
    g.setColour (colour::line);
    g.drawRoundedRectangle (area.reduced (0.5f), panelCorner, 1.0f);
    g.fillRect (322, 450, 1, 228);

    const auto left = juce::Justification::centredLeft;
    const auto label = [&] (const char* text, float x, float baseline)
    {
        drawText (g, text, textFont (15.0f, 0.1f), colour::muted, { x, baseline - 15.0f, 180.0f, 20.0f }, left);
    };
    label ("ARTIST", 126.0f, 509.0f);
    if (library.presets().back().isFactory())
        drawText (g, "Saved presets go here", textFont (15.0f), colour::muted, { 126.0f, 522.0f, 190.0f, 32.0f }, left);
    if (! saving)
        return;

    g.setColour (colour::line);
    g.fillRect (692, 450, 1, 228);
    drawText (g, "SAVE PRESET", mediumFont (16.0f, 0.16f), colour::ink, { 724.0f, 448.0f, 300.0f, 22.0f }, left);
    label ("NAME", 724.0f, 500.0f);
    label ("ARTIST", 724.0f, 580.0f);
    for (const auto* field : { &name, &by })
    {
        const auto box = field->getBounds().toFloat();
        g.setColour (colour::field);
        g.fillRoundedRectangle (box, 6.0f);
        g.setColour (field->hasKeyboardFocus (true) ? colour::accent : colour::line);
        g.drawRoundedRectangle (box.reduced (0.5f), 6.0f, 1.0f);
    }
    drawText (g, message, textFont (15.0f), colour::muted, { 724.0f, 648.0f, 360.0f, 36.0f }, left);
}

} // namespace nebula::ui
