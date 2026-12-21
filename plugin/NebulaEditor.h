#pragma once

#include "NebulaProcessor.h"
#include "ui/NebulaView.h"
#include "ui/Views.h"

namespace nebula::ui
{

// The plugin's window. Everything inside is laid out at 1440 x 720 and scaled to the window.
class NebulaEditor final : public juce::AudioProcessorEditor
{
public:
    explicit NebulaEditor (NebulaProcessor&);

    void paint (juce::Graphics& g) override { g.fillAll (colour::background); }
    void resized() override;
    int getControlParameterIndex (juce::Component&) override;

    void showAdv (bool shouldShowAdv);
    void setWindowPercent (int percent);
    void setNebulaMode (NebulaMode);

private:
    void showSettings();

    NebulaProcessor& processor;
    juce::SharedResourcePointer<Typefaces> typefaces;
    MenuLook menuLook;
    juce::Component content;   // scaled
    NebulaView nebula;         // not scaled, because it draws at the screen's own resolution
    Header header;
    MainView main;
    AdvView adv;
    juce::ParameterAttachment sync;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NebulaEditor)
};

} // namespace nebula::ui
