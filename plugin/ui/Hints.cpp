#include "Hints.h"

#include <map>
#include <vector>

namespace nebula::ui
{

namespace
{
const std::map<juce::String, const char*> controls
{
    { "size", "Length of each grain, from short and chopped to long and smooth" },
    { "density", "How close together the grains start: separate dots or a thick cloud" },
    { "position", "How far back in the sound the grains are taken from" },
    { "pitch", "Transposes the whole processed sound" },
    { "texture", "Scatters the grains, on top of SPREAD, JITTER and RANGE in ADV" },
    { "freeze", "Holds the sound, while the recording goes on" },
    { "bypass", "Lets the sound through untouched" },
    { "mix", "From the dry sound to the processed sound" },

    { "shape", "Swells in slowly on the left, attacks sharply on the right" },
    { "spread", "Scatters the grains from left to right" },
    { "jitter", "Makes the grains uneven, so the sound feels less mechanical" },
    { "reverse", "How many of the grains play backwards" },

    { "range", "Lets the grains pick from a wider stretch of the past" },
    { "roam", "The moment being read drifts slowly by itself" },
    { "stretch", "Slows the sound down without changing its pitch" },
    { "stretchTime", "How long STRETCH slows down before it returns to the present" },
    { "memory", "Records the grains again, softer and darker on each pass" },
    { "freezeMode", "What the FREEZE button does" },
    { "freezeStart", "FREEZE can wait for the beat, when it is pressed and when it is released" },
    { "freezeLength", "How much of the sound LOOP BAR repeats" },

    { "algorithm", "Gives the grains a behaviour of their own" },
    { "driftReach", "How far into the past the sound is pulled" },
    { "driftRate", "How fast time stretches and tightens" },
    { "driftWander", "How far the four currents of grains move apart" },
    { "driftReverse", "Grains play backwards while their current moves into the past" },
    { "orbitRadius", "How wide and how far away the satellites circle" },
    { "orbitRate", "How fast the satellites turn around" },
    { "orbitGap", "How much later each satellite repeats the sound" },
    { "orbitResonance", "How fast the satellites turn compared with each other" },
    { "orbitPlay", "With SYNC, the satellites play in turn or all together" },
    { "haloGlow", "From the grains alone to the halo alone" },
    { "haloDiffuse", "Blurs each note into the notes around it" },
    { "haloBloom", "How long the halo takes to die away" },
    { "haloTint", "Darker halo on the left, brighter on the right" },
    { "tideFlow", "How far the wave holds parts of the sound back" },
    { "tideRate", "How fast the wave travels" },
    { "tideSwell", "How much the wave makes lows and highs rise and fall" },
    { "tideWaves", "How many waves fit between the lows and the highs" },
    { "afterExpose", "How strong the images are" },
    { "afterRate", "How often a new image is taken" },
    { "afterLinger", "How long the images stay before they are gone" },
    { "afterBlur", "How much the images darken and dissolve with age" },

    { "recastOn", "Plays the notes of the sound again, in another matter" },
    { "recastMatter", "What the notes are made of" },
    { "recastAmount", "From the original sound to the notes played again" },
    { "recastNotes", "How many notes can play at the same time" },
    { "recastBright", "How bright the new matter is" },
    { "recastScale", "Moves each note to the nearest one of a scale" },
    { "recastKey", "The note that the scale begins on" },
    { "recastRetune", "How long a note takes to glide to its place. At zero, it jumps" },
    { "auroraOn", "Gives each frequency its own place from left to right" },
    { "auroraWidth", "How far each frequency leaves the centre. The lows stay there" },
    { "auroraRate", "How fast each frequency travels. At zero, they all stay in place" },
    { "siftOn", "Cuts every frequency that is too quiet. The rest is untouched" },
    { "siftAmount", "How loud a frequency must be to get through, from all to only a few" },
    { "siftTilt", "What gets through first: the lows on the left, the highs on the right" },
    { "siftSize", "A small FFT is quick and blurred, a large one clear and slow" },
    { "smearOn", "Melts the attacks, so that the notes flow into a pad" },
    { "smearAmount", "How far the attacks melt away" },
    { "smearLength", "How long each note is spread out" },
    { "combOn", "Makes the sound ring like a tuned string" },
    { "combFreq", "The frequency that the comb rings at" },
    { "combRing", "How long the comb goes on ringing" },
    { "combAmount", "How much of the ringing you hear" },
    { "sinkOn", "The pitch sinks slowly, then climbs back, in time with the song" },
    { "sinkCycle", "How long one fall and one rise take. It always follows the tempo" },
    { "sinkDepth", "How far the pitch sinks" },
    { "sinkTail", "How long the sound keeps sinking after it was played" },

    { "lfoShape", "Every shape, and the living LFOs" },
    { "lfoRate", "How fast the LFO moves" },
    { "lfoDepth", "Scales all that this LFO moves. Below zero, it goes the other way" },
    { "lfoPhase", "Shifts where the shape starts. On a living LFO, it picks another passage" },
    { "lfoBank", "The shapes after the first five" },
    { "lfoLean", "Leans the shape to one side" },
    { "lfoSmooth", "Rounds off the corners and the jumps" },
    { "lfoWild", "How far and how often it moves, from a calm star to a solar flare" },

    { "width", "From mono to extra wide, without touching the dry sound" },
    { "pan", "Leans the processed sound to one side without losing the other" },
    { "monoLow", "Keeps everything below this frequency in the centre" },
    { "cleanLowOn", "Leaves the lows as they came in. The grains only work above them" },
    { "cleanLow", "Where the clean lows end. Drag, or click to type" },
    { "inLevel", "Level of the sound going into Nebula" },
    { "outLevel", "Level of the sound leaving Nebula, dry sound included" },
};

const std::map<juce::String, std::vector<const char*>> choices
{
    { "algorithm", { "The granulator plays alone",
                     "Time stretches and tightens, while the pitch stays still",
                     "Three satellites circle in front of you, each with its own moment",
                     "A long, soft glow opens around every note",
                     "A wave rolls through the sound, from the lows to the highs",
                     "The loudest moments leave images that fade one by one" } },
    { "freezeMode", { "Holds the moment you hear when you press FREEZE", "Repeats what has just played, for as long as FREEZE is on" } },
    { "freezeStart", { "FREEZE starts and stops as soon as you click", "FREEZE waits for the next sixteenth note", "FREEZE waits for the next eighth note",
                       "FREEZE waits for the next beat", "FREEZE waits for the next half note", "FREEZE waits for the next bar" } },
    { "freezeLength", { "Repeats the last beat", "Repeats the last half note", "Repeats the last bar", "Repeats the last two bars",
                        "Repeats the last four bars" } },
    { "orbitResonance", { "All three satellites turn at the same speed",
                          "The middle satellite turns twice as fast as the outer, the inner four times",
                          "Closer speeds, so the satellites meet again every two turns" } },
    { "orbitPlay", { "The satellites take turns, starting again with every bar", "All three satellites play on every step" } },
    { "recastMatter", { "The softest and the darkest", "Round and full, like a soft organ", "The richest, warm and slightly rough", "Hollow and woody, like a clarinet" } },
    { "recastScale", { "Leaves the notes where they are", "Moves each note to the nearest semitone", "The seven notes of a major scale", "The seven notes of a natural minor scale",
                       "Minor, with a raised seventh note", "Five notes of the major scale, with no semitones", "Five notes of the minor scale, with no semitones" } },
    { "recastKey", { "The scale begins on C", "The scale begins on C#", "The scale begins on D", "The scale begins on D#", "The scale begins on E", "The scale begins on F",
                     "The scale begins on F#", "The scale begins on G", "The scale begins on G#", "The scale begins on A", "The scale begins on A#", "The scale begins on B" } },
    { "siftSize", { "The quickest and the most blurred", "Quick, with a rough lofi edge", "Clearer notes, softer attacks", "The clearest notes, the softest attacks" } },
    { "lfoShape", { "Round and smooth, back and forth", "Straight and even, back and forth", "Rises steadily, then drops at once",
                    "Falls steadily, then jumps back up", "Jumps between two values" } },
    { "lfoBank", { "One of the five first shapes", "Gathers slowly, then lets go", "Strikes at once and dies away", "In, a pause, out, a pause", "Two beats and a rest",
                   "Falls and bounces lower each time", "A short push at the start of each cycle", "Three uneven hits, as in ORBIT", "Climbs in four steps",
                   "Climbs in steps and comes back", "One long step, two short ones", "Shakes, then calms down", "A slow wave that trembles",
                   "Turns fast, then slower and slower", "One hit and its softer repeats", "Stays high, with one deep dip", "A small hill, then a big one",
                   "Wanders slowly, like a current", "Circles, then swings to the other side without warning", "A new place at every cycle, by chance" } },
};

// "lfo2Rate" and "lfo1Rate" are both "lfoRate".
juce::String plain (const juce::String& id) { return id.startsWith ("lfo") ? "lfo" + id.substring (4) : id; }
}

juce::String hintFor (const juce::String& id)
{
    const auto found = controls.find (plain (id));
    return found != controls.end() ? found->second : "";
}

juce::String hintForChoice (const juce::String& parameterID, int choice)
{
    const auto id = plain (parameterID);
    const auto index = static_cast<std::size_t> (choice);
    const auto found = choices.find (id);
    return found != choices.end() && index < found->second.size() ? found->second[index] : "";
}

} // namespace nebula::ui
