#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#if JUCE_MAC
 #include <CoreFoundation/CoreFoundation.h>
#endif

namespace test
{

// Puts a component on the screen as a window of its own.
inline void showOnScreen (juce::Component& window)
{
    window.addToDesktop (0);
    window.setVisible (true);
   #if JUCE_MAC
    // macOS gives a click only to the window that it shows in front at that place, and not under the menu bar. It takes a moment.
    window.setTopLeftPosition (40, 60);
    window.toFront (true);
    for (int i = 0; i < 100 && ! window.getPeer()->contains (window.getLocalBounds().getCentre(), true); ++i)
        CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.05, false);
   #endif
}

} // namespace test
