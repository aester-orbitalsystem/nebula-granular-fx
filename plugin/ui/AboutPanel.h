#pragma once

#include "About.h"
#include "Controls.h"
#include "Grid.h"

namespace nebula::ui
{

// The version, what to put in a report, and the licence, under the logo. It covers the whole view, so that a click beside the
// panel closes it and reaches no control. Only the logo stays in reach: it has its own way to close the panel.
class AboutPanel final : public juce::Component, private juce::Timer
{
public:
    static inline const juce::Rectangle<int> area { grid::margin, grid::top, 700, 336 };

    AboutPanel();

    void open();
    void close();
    bool isOpen() const { return opened; }
    void setSetup (const Setup&, int framesPerSecond);
    void setNewVersion (const juce::String& version);   // one that can be downloaded, or nothing
    void setLooksForVersions (bool);
    void setSolid (float amount);   // from 0, glass over the nebula, to 1, over ADV's panels

    std::function<void()> onClose;   // it asks to be closed
    std::function<void (bool)> onLooksForVersions;   // the choice was changed
    std::function<void (const juce::String&)> copy = [] (const juce::String& text) { juce::SystemClipboard::copyTextToClipboard (text); };
    std::function<void (const juce::URL&)> browse = [] (const juce::URL& page) { page.launchInDefaultBrowser(); };

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}
    bool keyPressed (const juce::KeyPress&) override;
    bool hitTest (int x, int y) override { return ! AboutButton::area.contains (x, y); }

private:
    class Link final : public PushButton
    {
    public:
        using PushButton::PushButton;
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    };
    // "0.1.0-alpha.3 is available", under the version.
    class Notice final : public PushButton
    {
    public:
        Notice() : PushButton ("New version") {}
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    };
    class Check final : public PushButton
    {
    public:
        explicit Check (const juce::String& name) : PushButton (name) { setClickingTogglesState (true); }
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    };
    class Cross final : public PushButton
    {
    public:
        Cross() : PushButton ("Close") {}
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    };

    void showCopied (bool);
    void timerCallback() override { showCopied (false); }

    bool opened = false;
    float solid = 0.0f;
    Setup setup;
    int framesPerSecond = 0;
    BoxButton manual { "OPEN THE MANUAL", true }, report { "REPORT A PROBLEM" }, idea { "SHARE AN IDEA" }, copyDetails { "COPY THESE DETAILS" };
    Link project { "GITHUB" }, licences { "LICENCES" };
    Notice notice;
    juce::String newVersion;
    Check versions { "LOOK FOR NEW VERSIONS" };
    Cross cross;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AboutPanel)
};

} // namespace nebula::ui
