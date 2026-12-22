#pragma once

#include "NebulaProcessor.h"
#include "ui/AdvView.h"
#include "ui/NebulaView.h"
#include "ui/PresetBrowser.h"
#include "ui/ViewFade.h"
#include "ui/Views.h"

namespace nebula::ui
{

// The plugin's window. Everything inside is laid out at 1440 x 720 and scaled to the window.
class NebulaEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NebulaEditor (NebulaProcessor&, const juce::File& presetsFolder = PresetLibrary::defaultFolder());

    void paint (juce::Graphics& g) override { g.fillAll (colour::background); }
    void resized() override;
    int getControlParameterIndex (juce::Component&) override;

    void showAdv (bool shouldShowAdv);
    void showBrowser (bool shouldShow, bool saving = false);   // the presets, in place of MAIN's controls
    void stepPreset (int step);   // to the next or the previous one
    void showPreset();   // names the current preset, and marks it if it was changed
    void setWindowPercent (int percent);
    void setNebulaMode (NebulaMode);
    void showModulation();   // moves the marks of the controls that an LFO moves
    void showSound (float seconds);   // moves the pictures in ADV

private:
    void showSettings();
    void applyFade();
    void timerCallback() override;

    NebulaProcessor& processor;
    juce::SharedResourcePointer<Typefaces> typefaces;
    MenuLook menuLook;
    juce::Component content;   // scaled
    NebulaView nebula;         // not scaled, because it draws at the screen's own resolution. Both views lie on it.
    Header header;
    MainView main;
    PresetLibrary library;
    PresetBrowser browser;
    AdvView adv;
    juce::ParameterAttachment sync;
    ViewFade fade;
    ViewFade browserFade;   // from the controls of MAIN to the presets
    double lastPresetCheck = 0.0;
    double lastTick = 0.0, lastPicture = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NebulaEditor)
};

} // namespace nebula::ui
