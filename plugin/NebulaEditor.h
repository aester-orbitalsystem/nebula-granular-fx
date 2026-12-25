#pragma once

#include "NebulaProcessor.h"
#include "ui/AboutPanel.h"
#include "ui/AdvView.h"
#include "ui/FxView.h"
#include "ui/NebulaView.h"
#include "ui/PresetBrowser.h"
#include "ui/SkyCaption.h"
#include "ui/ViewFade.h"
#include "ui/Views.h"

namespace nebula::ui
{

// The plugin's window. Everything inside is laid out at 1440 x 720 and scaled to the window.
class NebulaEditor final : public juce::AudioProcessorEditor, public KeyboardUser, public MenuWindow, private juce::Timer, private juce::ChangeListener
{
public:
    // With a view given, the controls lie on that one, which belongs to another window: see Guest.
    explicit NebulaEditor (NebulaProcessor&, const juce::File& presetsFolder = PresetLibrary::defaultFolder(), NebulaView* shared = nullptr);
    ~NebulaEditor() override;

    void paint (juce::Graphics& g) override { g.fillAll (colour::background); }
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override;   // anywhere in the window
    int getControlParameterIndex (juce::Component&) override;

    void showView (View);
    void showBrowser (bool shouldShow, bool saving = false);   // the presets, in place of MAIN's controls
    void showAbout (bool shouldShow);   // the version panel
    void useUpdates (UpdateCheck&);     // tells of new versions, there and beside the name. In a host, the processor's
    void placeGlass();
    void showHeld (float amount, juce::Colour);
    void followLogo (bool canHold);                // whether it is held
    void followSwitches (float seconds);           // BYPASS dims the window, PANIC puts the nebula out for a moment
    void followHand();                             // the mouse on the bare nebula
    void showStage (const visual::Stage&);         // what the window does meanwhile, see visual/README.md
    void stepPreset (int step);   // to the next or the previous one
    void drawSound();             // RANDOM
    void showLocks();             // what it leaves alone
    void showPreset();   // names the current preset, and marks it if it was changed
    void setWindowPercent (int percent);
    void setNebulaMode (NebulaMode);
    void showModulation();   // moves the marks of the controls that an LFO moves
    // A ring answers to the mouse only on the ring. Its name counts here too.
    static const juce::Component* controlAt (const juce::Component& under, juce::Point<int>);
    void showHintOf (const juce::Component*);   // what a control in ADV or FX does, or nothing
    LfoLinks& lfoLinks() { return links; }
    void showSound (float seconds);   // moves the pictures in ADV and FX
    void showLfos (float seconds);

private:
    struct HoverListener final : juce::MouseListener
    {
        explicit HoverListener (NebulaEditor& e) : editor (e) {}
        void mouseEnter (const juce::MouseEvent& e) override { editor.pointAt (controlAt (*e.eventComponent, e.getPosition())); }
        void mouseMove (const juce::MouseEvent& e) override { mouseEnter (e); }
        void mouseDrag (const juce::MouseEvent& e) override { if (! editor.links.carry.has_value()) mouseEnter (e); }
        void mouseUp (const juce::MouseEvent& e) override { mouseDrag (e); }
        void mouseExit (const juce::MouseEvent&) override { editor.pointAt (nullptr); }
        NebulaEditor& editor;
    };

    // Over everything while the controls are away.
    struct Veil final : juce::Component
    {
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}
    };

    // An LFO on its way from its tab to a control.
    void followCarried();
    void dropCarried();
    void endCarry();
    void showLinks();

    void showSetup();
    void showUpdates();
    void changeListenerCallback (juce::ChangeBroadcaster*) override { showUpdates(); }
    void showSettings();
    void updateHint();
    void pointAt (const juce::Component*);   // the mouse is on this control, or beside them all
    void applyFade();
    void timerCallback() override;

    NebulaProcessor& processor;
    juce::SharedResourcePointer<Typefaces> typefaces;
    LfoLinks links { processor };
    const std::unique_ptr<NebulaView> ownView;
    NebulaView& nebula;        // not scaled, because it draws at the screen's own resolution. Everything lies on it.
    Header header;
    MainView main;
    // The sounds before each throw of RANDOM, with the preset they came from.
    struct Before { Preset sound, preset; };
    std::vector<Before> draws;
    std::vector<NameLock*> nameLocks;
    int shownLocks = -1;
    PresetLibrary library;
    PresetBrowser browser;
    AdvView adv;
    FxView fx;
    SideLevels levels;
    Corners corners;
    AboutPanel about;
    UpdateCheck* updates = nullptr;
    bool hasLooked = false;   // for a new version
    Veil veil;
    CarriedLfo carried { links };
    std::vector<ValueControl*> controls;    // all of them
    const juce::Component* held = nullptr;  // the view or the waiting effect that an LFO is being held over, and since when
    double heldSince = 0.0;
    HoverListener hover { *this };
    double leftControl = 0.0;   // when the mouse left the control whose hint is shown; 0 while it is there
    juce::String carryHint, hoverHint, menuHint;
    juce::ParameterAttachment sync;
    View view = View::main;
    ViewSwitch fade;
    ViewFade browserFade;   // from the controls of MAIN to the presets
    ViewFade aboutFade;
    visual::Stage stage;
    float bypassed = 0.0f;                 // how far the window is dimmed
    float sincePanic = 10.0f;              // seconds
    float nebulaLight = 1.0f;
    bool isHolding = false;   // the logo, long enough
    StarWait starWait;
    // Another plugin's controls that take the place of these for a while, NebulaGuest.cpp.
    struct Guest;
    struct EndGuest { void operator() (Guest*) const; };
    void followGuest (const visual::Stage&, float seconds);
    void endGuest();
    void resizeGuest();
    bool isSeen() const { return isGuest || isShowing(); }
    const bool isGuest;
    bool isAway = false;        // the picture shows another window's controls
    float presence = 1.0f;      // of the controls, 0 while they are away
    std::unique_ptr<Guest, EndGuest> guest;
    SkyCaption caption;
    void nameSky (float seconds);
    juce::Time skyTime() const;   // the day that the sky goes by
    int starsSeen = 0;   // still to pass, the last time we looked
    double lastPresetCheck = 0.0;
    double lastTick = 0.0, lastPicture = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NebulaEditor)
};

} // namespace nebula::ui
