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
const juce::Rectangle<int> panelArea { grid::left, grid::bottom - 268, grid::right - grid::left, 268 };

// The line below the list. USER holds presets from anyone, so it says whose they are.
juce::String lineAbout (const Preset& p)
{
    return p.own && p.artist.isNotEmpty() ? ("By " + p.artist + (p.description.isEmpty() ? "" : ". " + p.description)) : p.description;
}
}

class NameList::Name final : public juce::Button
{
public:
    explicit Name (const Entry& e) : Button (e.name), chosen (e.chosen), onHover (e.onHover)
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

    void buttonStateChanged() override
    {
        if (const bool now = isOver(); onHover != nullptr && std::exchange (over, now) != now)
            onHover (now);
    }

    const bool chosen;

private:
    std::function<void (bool)> onHover;
    bool over = false;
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

TagButton::TagButton (const juce::String& tag, const juce::String& idPrefix) : PushButton (tag)
{
    setComponentID (idPrefix + tag);
    setClickingTogglesState (true);
}

int TagButton::bestWidth() const { return juce::roundToInt (juce::GlyphArrangement::getStringWidth (textFont (15.0f, 0.06f), getName())) + 26; }

void TagButton::setLit (bool isLit)
{
    if (std::exchange (lit, isLit) != isLit)
        repaint();
}

void TagButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat();
    const bool on = getToggleState();
    const float corner = 0.5f * area.getHeight();
    g.setColour (colour::accentFill.withAlpha (on ? 1.0f : lit ? 0.75f : highlighted ? 0.5f : 0.0f));
    g.fillRoundedRectangle (area, corner);
    g.setColour (on ? colour::accent : lit ? colour::muted : colour::strongLine);
    g.drawRoundedRectangle (area.reduced (0.5f), corner - 0.5f, 1.0f);
    drawText (g, getName(), textFont (15.0f, 0.06f), on || lit || highlighted ? colour::ink : colour::muted, area);
    drawFocus (g, *this, area, corner);
}

PresetBrowser::Field::Field (const juce::String& title)
{
    setTitle (title);
    setComponentID ("preset" + title);
    dressField (*this, textFont (16.0f));
    setIndents (14, 0);
    setJustification (juce::Justification::centredLeft);
    setInputRestrictions (60);
}

PresetBrowser::PresetBrowser (NebulaProcessor& p, PresetLibrary& l) : processor (p), library (l)
{
    for (auto* c : std::initializer_list<juce::Component*> { &init, &factory, &user, &artists, &presets, &reach })
        addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &cancel, &confirm, &name, &by, &about })
        addChildComponent (c);
    reach.setComponentID ("showInFolder");
    confirm.setComponentID ("confirmSave");
    cancel.setComponentID ("cancelSave");
    init.setBounds (112, 440, 190, 34);
    factory.setBounds (112, 493, 190, 32);
    user.setBounds (112, 527, 190, 32);
    artists.setBounds (112, 592, 198, 92);
    reach.setBounds (1158, 648, 170, 32);
    name.setBounds (338, 496, 488, 34);
    by.setBounds (840, 496, 488, 34);
    about.setBounds (338, 605, 729, 34);
    about.setInputRestrictions (Preset::longestDescription);
    about.setTextToShowWhenEmpty ("One short line", colour::muted);
    cancel.setBounds (1098, 646, 110, 34);
    confirm.setBounds (1218, 646, 110, 34);
    const auto addTags = [this] (juce::OwnedArray<TagButton>& buttons, const char* prefix, int x, int y)
    {
        for (const auto& each : presetTags())
        {
            auto* button = buttons.add (new TagButton (each, prefix));
            addChildComponent (button);
            button->setBounds (x, y, button->bestWidth(), 28);
            x = button->getRight() + 8;
        }
    };
    addTags (filters, "tag:", 338, 438);
    addTags (marks, "mark:", 492, 541);
    for (auto* button : filters)
        button->onClick = [this, button]
        {
            tag = button->getToggleState() ? button->getName() : juce::String {};
            for (auto* other : filters)
                other->setToggleState (other->getName() == tag, juce::dontSendNotification);
            rebuild (true);
        };

    reach.onClick = [this] { showInFolder(); };
    cancel.onClick = [this] { setSaving (false); };
    confirm.onClick = [this] { savePreset(); };
    for (auto* field : { &name, &by, &about })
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
        const bool own = current.own;   // a preset that comes with Nebula is never replaced
        name.setText (own ? current.name : juce::String {}, false);
        by.setText (own ? current.artist : library.lastArtist(), false);
        shelf = Shelf::user;
        const auto* stored = library.find (current);   // a project from before tags knows the preset without them
        const auto& known = stored != nullptr ? *stored : current;
        about.setText (own ? known.description : juce::String {}, false);
        for (auto* mark : marks)
            mark->setToggleState (own && known.tags.contains (mark->getName()), juce::dontSendNotification);
    }
    else if (! wasOpen)
        turnTo (current);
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
    turnTo (processor.preset());
    rebuild (true);
}

void PresetBrowser::setSaving (bool shouldSave)
{
    saving = shouldSave;
    for (auto* c : std::initializer_list<juce::Component*> { &cancel, &confirm, &name, &by, &about })
        c->setVisible (saving);
    for (auto* mark : marks)
        mark->setVisible (saving);
    for (auto* filter : filters)
        filter->setVisible (! saving);
    presets.setVisible (! saving);
    reach.setVisible (! saving);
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

void PresetBrowser::turnTo (const Preset& preset)
{
    shelf = preset.own ? Shelf::user : preset.isArtist() ? Shelf::artist : Shelf::factory;
    artist = preset.isArtist() ? preset.artist : juce::String {};
}

bool PresetBrowser::isOnShelf (const Preset& preset) const
{
    switch (shelf)
    {
        case Shelf::factory: return preset.isFactory();
        case Shelf::user:    return preset.own;
        case Shelf::artist:  return preset.isArtist() && preset.artist.equalsIgnoreCase (artist);
    }
    return false;
}

void PresetBrowser::show (Shelf newShelf, const juce::String& newArtist)
{
    shelf = newShelf;
    artist = newArtist;
    if (saving)
        setSaving (false);
    else
        rebuild (true);
}

bool PresetBrowser::passes (const Preset& preset) const { return tag.isEmpty() || preset.tags.contains (tag); }

std::vector<Preset> PresetBrowser::steps() const
{
    std::vector<Preset> found { initPreset() };
    std::copy_if (library.presets().begin(), library.presets().end(), std::back_inserter (found), [this] (const Preset& p) { return passes (p); });
    return found;
}

void PresetBrowser::point (const juce::String& description, const juce::StringArray& tags, bool isOver)
{
    isPointing = isOver;
    pointed = isOver ? description : juce::String {};
    for (auto* filter : filters)
        filter->setLit (isOver && tags.contains (filter->getName()));
    repaint();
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

    point ({}, {}, false);
    if (shelf == Shelf::artist && std::none_of (library.presets().begin(), library.presets().end(), [&] (const Preset& p) { return isOnShelf (p); }))
        shelf = Shelf::factory;   // a project from another version of Nebula
    const auto current = processor.preset();
    const auto load = [this] (const Preset& preset)
    {
        processor.loadPreset (preset);
        if (saving)
            return setSaving (false);
        rebuild (false);
        juce::NullCheckedInvocation::invoke (onChange);
    };
    init.setColumns ({ { {}, { { initPreset().name, current.isInit(), later ([load] { load (initPreset()); }),
                                 [this] (bool isOver) { point ("Every setting back to where a new Nebula starts", {}, isOver); } } } } }, { 0, 190, 190, 34, 34 }, false);
    factory.setColumns ({ { {}, { { "FACTORY", shelf == Shelf::factory, later ([this] { show (Shelf::factory); }) } } } }, { 0, 190, 190, 32, 32 }, false);
    user.setColumns ({ { {}, { { "USER", shelf == Shelf::user, later ([this] { show (Shelf::user); }) } } } }, { 0, 190, 190, 32, 32 }, false);

    NameList::Column people;
    std::vector<NameList::Column> columns;
    std::vector<NameList::Entry> flat;
    for (const auto& preset : library.presets())
    {
        if (preset.isArtist() && (people.entries.empty() || ! people.entries.back().name.equalsIgnoreCase (preset.artist)))
            people.entries.push_back ({ preset.artist, isOnShelf (preset), later ([this, who = preset.artist] { show (Shelf::artist, who); }) });
        if (preset.isFactory() && shelf == Shelf::factory && (columns.empty() || columns.back().label != preset.group))
            columns.push_back ({ preset.group, {} });   // also when the tag leaves nothing in it
        if (! isOnShelf (preset) || ! passes (preset))
            continue;
        NameList::Entry entry { preset.name, preset.isSameAs (current), later ([load, preset] { load (preset); }),
                                [this, about = lineAbout (preset), tags = preset.tags] (bool isOver) { point (about, tags, isOver); } };
        if (preset.isFactory())
            columns.back().entries.push_back (std::move (entry));
        else
            flat.push_back (std::move (entry));
    }
    artists.setColumns ({ people }, { 0, 190, 190, 34, 32 }, showChosen);

    if (shelf != Shelf::factory)
    {
        const std::size_t perColumn = std::max<std::size_t> (columnRows, (flat.size() + columnCount - 1) / columnCount);
        for (std::size_t i = 0; i < flat.size(); ++i)
        {
            if (i % perColumn == 0)
                columns.emplace_back();
            columns.back().entries.push_back (std::move (flat[i]));
        }
    }
    const int labels = shelf == Shelf::factory ? 21 : 0;
    presets.setBounds (338, shelf == Shelf::factory ? 474 : 478, 1000, labels + columnRows * 25);
    presets.setColumns (std::move (columns), { labels, 197, 189, 25, 24 }, showChosen);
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
    for (const auto* mark : marks)
        if (mark->getToggleState())
            preset.tags.add (mark->getName());
    preset.description = about.getText();
    if (const auto saved = library.save (preset); saved.failed())
    {
        message = "Could not write the file";
        repaint();
        return;
    }
    processor.setPreset (preset);
    turnTo (preset);
    tag.clear();   // or it could be out of sight
    for (auto* filter : filters)
        filter->setToggleState (false, juce::dontSendNotification);
    setSaving (false);
}

void PresetBrowser::showInFolder()
{
    library.refresh();
    if (const auto* current = library.find (processor.preset()); current != nullptr && current->file.existsAsFile())
        return reveal (current->file);
    library.userFolder().createDirectory();
    reveal (library.folder());   // not USER's own: presets from before it are beside it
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
    g.fillRect (322, 444, 1, 228);
    g.fillRect (112, 483, 190, 1);

    const auto left = juce::Justification::centredLeft;
    const auto label = [&] (const char* text, float x, float baseline)
    {
        drawText (g, text, textFont (15.0f, 0.1f), colour::muted, { x, baseline - 15.0f, 260.0f, 20.0f }, left);
    };
    label ("ARTIST", 126.0f, 582.0f);
    const auto has = [&] (auto&& test) { return std::any_of (library.presets().begin(), library.presets().end(), test); };
    if (! has ([] (const Preset& p) { return p.isArtist(); }))
        drawText (g, "None yet", textFont (15.0f), colour::muted, { 126.0f, 592.0f, 176.0f, 32.0f }, left);
    if (! saving)
    {
        const auto current = processor.preset();
        const auto* stored = library.find (current);
        drawText (g, isPointing ? pointed : lineAbout (stored != nullptr ? *stored : current), textFont (15.0f, 0.01f),
                  isPointing ? colour::ink : colour::muted, { 352.0f, 654.0f, 790.0f, 20.0f }, left);
        const bool isBare = ! has ([this] (const Preset& p) { return isOnShelf (p); });
        if (isBare || ! has ([this] (const Preset& p) { return isOnShelf (p) && passes (p); }))
            drawText (g, isBare ? juce::String { "The presets you save go here" } : "Nothing here for " + tag, textFont (15.0f, 0.02f), colour::muted, { 352.0f, 499.0f, 500.0f, 20.0f }, left);
        return;
    }

    drawText (g, "SAVE PRESET", mediumFont (16.0f, 0.16f), colour::ink, { 338.0f, 442.0f, 300.0f, 22.0f }, left);
    label ("NAME", 338.0f, 487.0f);
    label ("MADE BY", 840.0f, 487.0f);
    label ("WORKS BEST ON", 338.0f, 560.0f);
    label ("DESCRIPTION, OPTIONAL", 338.0f, 598.0f);
    for (const auto* field : { &name, &by, &about })
    {
        const auto box = field->getBounds().toFloat();
        g.setColour (colour::field);
        g.fillRoundedRectangle (box, 6.0f);
        g.setColour (field->hasKeyboardFocus (true) ? colour::accent : colour::line);
        g.drawRoundedRectangle (box.reduced (0.5f), 6.0f, 1.0f);
    }
    drawText (g, message, textFont (15.0f), colour::muted, { 338.0f, 646.0f, 729.0f, 34.0f }, left);
}

} // namespace nebula::ui
