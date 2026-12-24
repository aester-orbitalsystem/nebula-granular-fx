#pragma once

#include "Parameters.h"

// How the controls write their values.
namespace nebula::ui
{

inline juce::String inMs (float v)
{
    return v < 10.0f ? juce::String (v, 1) + " ms" : v < 999.5f ? juce::String (juce::roundToInt (v)) + " ms" : juce::String (v / 1000.0f, 2) + " s";
}
inline juce::String asOverlap (float v)
{
    return juce::String::fromUTF8 ("\xc3\x97 ") + (v < 9.95f ? juce::String (v, 1) : juce::String (juce::roundToInt (v)));
}
inline juce::String signedValue (float v) { return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v)); }
inline juce::String inSemitones (float v) { return signedValue (v) + " st"; }
inline juce::String inPercent (float v) { return juce::String (juce::roundToInt (v)) + " %"; }
inline juce::String inSignedPercent (float v) { return signedValue (v) + " %"; }
inline juce::String inHz (float v) { return juce::String (v, v < 9.995f ? 2 : 1) + " Hz"; }
inline juce::String inDegrees (float v) { return juce::String (juce::roundToInt (v)) + juce::String::fromUTF8 ("\xc2\xb0"); }
inline juce::String inWhole (float v) { return juce::String (juce::roundToInt (v)); }
inline juce::String inWaves (float v) { return juce::String (v, 1); }
inline juce::String asPan (float v)
{
    const int side = juce::roundToInt (v);
    return side == 0 ? juce::String ("C") : (side < 0 ? "L " : "R ") + juce::String (std::abs (side));
}
inline juce::String asCutoff (float hz) { return hz <= StereoField::lowestHz ? juce::String ("OFF") : juce::String (juce::roundToInt (hz)) + " Hz"; }
inline juce::String asFrequency (float hz) { return hz < 999.5f ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000.0f, 1) + " kHz"; }
inline juce::String asDepth (float semitones) { return juce::String (sunkBy (semitones), 1) + " st"; }
inline juce::String inDecibels (float db)
{
    return db <= -60.0f ? juce::String::fromUTF8 ("-\xe2\x88\x9e dB") : (db >= 0.05f ? "+" : "") + juce::String (db, 1) + " dB";
}

} // namespace nebula::ui
