#pragma once

#include "Controls.h"
#include "Presets.h"

class NebulaProcessor;

namespace nebula::ui
{

// Names in columns. Scrolls with the wheel when they do not all fit.
class NameList final : public juce::Component
{
public:
    struct Entry
    {
        juce::String name;
        bool chosen = false;
        std::function<void()> onClick;
    };
    struct Column
    {
        juce::String label;   // stays in place while the names scroll
        std::vector<Entry> entries;
    };
    struct Spacing
    {
        int labelHeight = 0, columnPitch = 200, columnWidth = 192, rowPitch = 28, rowHeight = 28;
    };

    NameList();
    ~NameList() override;
    // Stays where it was scrolled to, unless the chosen name would be out of sight and the list is asked to show it.
    void setColumns (std::vector<Column>, Spacing, bool showChosen);
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    class Name;
    int rowsHeight() const;
    void scrollTo (float place);

    std::vector<Column> columns;
    Spacing spacing;
    juce::Component window;   // clips the names
    juce::OwnedArray<Name> names;
    float scrolled = 0.0f;
};

// The presets, in place of MAIN's controls: Factory and the artists on the left, their presets beside them, and the
// form that saves one. It covers the whole view, so that every place is in design pixels of the window.
// A click beside the panel closes it, unless the form is open: what was typed would be lost.
class PresetBrowser final : public juce::Component, public juce::AsyncUpdater
{
public:
    PresetBrowser (NebulaProcessor&, PresetLibrary&);

    void open (bool saving);
    void close();
    bool isOpen() const { return opened; }
    bool isSaving() const { return opened && saving; }
    void follow();   // shows the current preset, if open

    std::function<void()> onChange;   // another preset is loaded, or the form opened or closed
    std::function<void()> onClose;    // it asks to be closed
    std::function<void (const juce::File&)> reveal = [] (const juce::File& file) { file.revealToUser(); };

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void handleAsyncUpdate() override;   // does what the last click on a name asked for

private:
    class Field final : public juce::TextEditor
    {
    public:
        explicit Field (const juce::String& title);
    };

    void focusOfChildComponentChanged (FocusChangeType) override { repaint(); }
    void visibilityChanged() override { startTyping(); }   // it fades in after it opens
    void startTyping();
    void setSaving (bool);
    void showArtist (const juce::String& artist);
    void rebuild (bool showChosen);
    void checkForm();
    void savePreset();
    void showInFolder();

    NebulaProcessor& processor;
    PresetLibrary& library;
    bool opened = false, saving = false;
    juce::String artist;    // whose presets are shown; empty for Factory
    std::function<void()> clicked;   // waits for handleAsyncUpdate
    juce::String message;   // beside the form's buttons
    NameList factory, artists, presets;
    BoxButton show { "SHOW IN FOLDER" }, cancel { "CANCEL" }, confirm { "SAVE PRESET", true };
    Field name { "Name" }, by { "Artist" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetBrowser)
};

} // namespace nebula::ui
