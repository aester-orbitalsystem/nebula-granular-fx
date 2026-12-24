#pragma once

#include "Surprises.h"

#include <juce_core/juce_core.h>

namespace nebula::ui
{

// What the calendar changes in the nebula. Only the computer's date counts: no place, no network.
// See "The hidden moments" in visual/README.md.
namespace sky
{
// Where the Sun is along its path among the stars, in degrees. Meteor showers come back at the same place every year,
// whatever the calendar does with leap years. Within 0.03 degrees, or 40 minutes, for this century.
double sunLongitude (juce::Time);              // equinox of 2000, as in the tables of meteor showers
double sunLongitudeOfDate (juce::Time);        // equinox of that day: 0, 90, 180 and 270 begin the seasons

// How many shooting stars one loading of the plugin gets on average from the showers of that day, 0 between them.
float starsExpected (juce::Time);
// How many one loading gets. Without a shower: one, 1 time in 50.
int drawStars (juce::Time, juce::Random&);

visual::Visitors visitors (juce::Time);
bool hasColours (juce::Time);   // 20 October

// What the window writes when one of them can be seen. The number tells them apart, 0 to 31.
struct Words { const char* name = nullptr; const char* line = nullptr; int number = 0; };
Words wordsOfShower (juce::Time);   // the strongest shower of that day, without a name when there is none
// What there is to see now, or no name: seen is what the nebula shows at this moment, see visual::Stage.
Words wordsOf (juce::Time, const visual::Visitors& seen);
}

} // namespace nebula::ui
