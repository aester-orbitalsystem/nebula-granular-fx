#pragma once

#include "Connections.h"
#include "GrainEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace nebula
{

// IDs are saved in users' projects and automation. Never change or reuse one after a release.
namespace id
{
inline const juce::ParameterID size { "size", 1 };
inline const juce::ParameterID density { "density", 1 };
inline const juce::ParameterID position { "position", 1 };
inline const juce::ParameterID pitch { "pitch", 1 };
inline const juce::ParameterID texture { "texture", 1 };
inline const juce::ParameterID bypass { "bypass", 1 };   // the host's own switch too
inline const juce::ParameterID freeze { "freeze", 1 };
inline const juce::ParameterID mix { "mix", 1 };
inline const juce::ParameterID sync { "sync", 1 };
inline const juce::ParameterID sizeNote { "sizeNote", 1 };
inline const juce::ParameterID densityNote { "densityNote", 1 };
inline const juce::ParameterID positionNote { "positionNote", 1 };

inline const juce::ParameterID algorithm { "algorithm", 1 };
inline const juce::ParameterID driftReach { "driftReach", 1 };
inline const juce::ParameterID driftReachNote { "driftReachNote", 1 };
inline const juce::ParameterID driftRate { "driftRate", 1 };
inline const juce::ParameterID driftRateNote { "driftRateNote", 1 };
inline const juce::ParameterID driftWander { "driftWander", 1 };
inline const juce::ParameterID driftReverse { "driftReverse", 1 };

inline const juce::ParameterID shape { "shape", 1 };
inline const juce::ParameterID reverse { "reverse", 1 };
inline const juce::ParameterID memory { "memory", 1 };
inline const juce::ParameterID stretch { "stretch", 1 };
inline const juce::ParameterID stretchTime { "stretchTime", 1 };
inline const juce::ParameterID stretchTimeNote { "stretchTimeNote", 1 };

inline const juce::ParameterID orbitRadius { "orbitRadius", 1 };
inline const juce::ParameterID orbitRate { "orbitRate", 1 };
inline const juce::ParameterID orbitRateNote { "orbitRateNote", 1 };
inline const juce::ParameterID orbitGap { "orbitGap", 1 };
inline const juce::ParameterID orbitGapNote { "orbitGapNote", 1 };
inline const juce::ParameterID orbitResonance { "orbitResonance", 1 };
inline const juce::ParameterID orbitPlay { "orbitPlay", 1 };

inline const juce::ParameterID haloGlow { "haloGlow", 1 };
inline const juce::ParameterID haloDiffuse { "haloDiffuse", 1 };
inline const juce::ParameterID haloBloom { "haloBloom", 1 };
inline const juce::ParameterID haloBloomNote { "haloBloomNote", 1 };
inline const juce::ParameterID haloTint { "haloTint", 1 };

inline const juce::ParameterID tideFlow { "tideFlow", 1 };
inline const juce::ParameterID tideFlowNote { "tideFlowNote", 1 };
inline const juce::ParameterID tideRate { "tideRate", 1 };
inline const juce::ParameterID tideRateNote { "tideRateNote", 1 };
inline const juce::ParameterID tideSwell { "tideSwell", 1 };
inline const juce::ParameterID tideWaves { "tideWaves", 1 };

inline const juce::ParameterID spread { "spread", 1 };
inline const juce::ParameterID jitter { "jitter", 1 };
inline const juce::ParameterID range { "range", 1 };
inline const juce::ParameterID rangeNote { "rangeNote", 1 };
inline const juce::ParameterID roam { "roam", 1 };
inline const juce::ParameterID width { "width", 1 };
inline const juce::ParameterID pan { "pan", 1 };
inline const juce::ParameterID monoLow { "monoLow", 1 };
inline const juce::ParameterID inLevel { "inLevel", 1 };
inline const juce::ParameterID outLevel { "outLevel", 1 };
inline const juce::ParameterID afterExpose { "afterExpose", 1 };
inline const juce::ParameterID afterRate { "afterRate", 1 };
inline const juce::ParameterID afterRateNote { "afterRateNote", 1 };
inline const juce::ParameterID afterLinger { "afterLinger", 1 };
inline const juce::ParameterID afterLingerNote { "afterLingerNote", 1 };
inline const juce::ParameterID afterBlur { "afterBlur", 1 };

inline const juce::ParameterID freezeMode { "freezeMode", 1 };
inline const juce::ParameterID freezeStart { "freezeStart", 1 };
inline const juce::ParameterID freezeLength { "freezeLength", 1 };

inline const juce::ParameterID siftOn { "siftOn", 1 };
inline const juce::ParameterID siftAmount { "siftAmount", 1 };
inline const juce::ParameterID siftTilt { "siftTilt", 1 };
inline const juce::ParameterID siftSize { "siftSize", 1 };

inline const juce::ParameterID smearOn { "smearOn", 1 };
inline const juce::ParameterID smearAmount { "smearAmount", 1 };
inline const juce::ParameterID smearLength { "smearLength", 1 };
inline const juce::ParameterID smearLengthNote { "smearLengthNote", 1 };

inline const juce::ParameterID combOn { "combOn", 1 };
inline const juce::ParameterID combFreq { "combFreq", 1 };
inline const juce::ParameterID combRing { "combRing", 1 };
inline const juce::ParameterID combRingNote { "combRingNote", 1 };
inline const juce::ParameterID combAmount { "combAmount", 1 };

inline const juce::ParameterID sinkOn { "sinkOn", 1 };
inline const juce::ParameterID sinkCycle { "sinkCycle", 1 };
inline const juce::ParameterID sinkDepth { "sinkDepth", 1 };
inline const juce::ParameterID sinkTail { "sinkTail", 1 };
inline const juce::ParameterID sinkTailNote { "sinkTailNote", 1 };

inline const juce::ParameterID recastOn { "recastOn", 1 };
inline const juce::ParameterID recastMatter { "recastMatter", 1 };
inline const juce::ParameterID recastAmount { "recastAmount", 1 };
inline const juce::ParameterID recastNotes { "recastNotes", 1 };
inline const juce::ParameterID recastBright { "recastBright", 1 };
inline const juce::ParameterID recastScale { "recastScale", 1 };
inline const juce::ParameterID recastKey { "recastKey", 1 };
inline const juce::ParameterID recastRetune { "recastRetune", 1 };

inline const juce::ParameterID auroraOn { "auroraOn", 1 };
inline const juce::ParameterID auroraWidth { "auroraWidth", 1 };
inline const juce::ParameterID cleanLowOn { "cleanLowOn", 1 };
inline const juce::ParameterID cleanLow { "cleanLow", 1 };
inline const juce::ParameterID auroraRate { "auroraRate", 1 };


// lfo is 1 or 2. For example, lfo (2, "Depth") is "lfo2Depth".
inline juce::ParameterID lfo (int number, const char* setting) { return { "lfo" + juce::String (number) + setting, 1 }; }
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

// DEPTH of SINK as it is written, from the value that is stored, and back.
float sunkBy (float sinkDepth);
float sinkDepthFor (float sunk);

// Where the LFOs move a control to now, from 0 to 1 on its own scale. The parameter is the one the control
// shows: in SYNC, the one in notes.
float movedByLfos (const juce::RangedAudioParameter&, ModTarget, bool synced, const Modulation&);

// Where a length of time is on a control for RANGE, from 0 to 1. In SYNC the control is in notes.
float placeOfSeconds (const juce::RangedAudioParameter&, bool synced, double seconds, double secondsPerQuarter);

// The target that a value of an LFO's old Target parameter stands for. The menu is gone, but projects, presets and
// automation from alpha 1 still use it. It moves its target by the whole DEPTH, unless there is an amount for it.
ModTarget targetOf (float parameterValue);

// An LFO's shape is in two parameters: the five first ones in Shape, and the bank after them in Bank, which wins unless
// it is at 0. A bank inside Shape would have moved the automation of older projects to other shapes.
LfoShape shapeOf (float shape, float bank);
struct LfoPlace { int shape, bank; };   // the values of both. Shape is -1 when it makes no difference.
LfoPlace placeOf (LfoShape);
juce::String nameOf (LfoShape);

// Reads the current values without locking, for the audio thread.
class ParameterReader
{
public:
    ParameterReader (juce::AudioProcessorValueTreeState& state, const SharedLfoAmounts& amounts);
    EngineParams read() const;

private:
    struct LfoReader
    {
        LfoReader (juce::AudioProcessorValueTreeState& state, const SharedLfoAmounts& amounts, int number);
        LfoParams read() const;

        const SharedLfoAmounts& amounts;
        const int index;
        const std::atomic<float>& target;
        const std::atomic<float>& shape;
        const std::atomic<float>& rate;
        const std::atomic<float>& rateNote;
        const std::atomic<float>& depth;
        const std::atomic<float>& phase;
        const std::atomic<float>& bank;
        const std::atomic<float>& lean;
        const std::atomic<float>& smooth;
        const std::atomic<float>& wild;
    };

    const std::atomic<float>& size;
    const std::atomic<float>& density;
    const std::atomic<float>& position;
    const std::atomic<float>& pitch;
    const std::atomic<float>& texture;
    const std::atomic<float>& freeze;
    const std::atomic<float>& mix;
    const std::atomic<float>& sync;
    const std::atomic<float>& sizeNote;
    const std::atomic<float>& densityNote;
    const std::atomic<float>& positionNote;
    const std::atomic<float>& algorithm;
    const std::atomic<float>& driftReach;
    const std::atomic<float>& driftReachNote;
    const std::atomic<float>& driftRate;
    const std::atomic<float>& driftRateNote;
    const std::atomic<float>& driftWander;
    const std::atomic<float>& driftReverse;
    const std::atomic<float>& shape;
    const std::atomic<float>& reverse;
    const std::atomic<float>& memory;
    const std::atomic<float>& stretch;
    const std::atomic<float>& stretchTime;
    const std::atomic<float>& stretchTimeNote;
    const std::atomic<float>& orbitRadius;
    const std::atomic<float>& orbitRate;
    const std::atomic<float>& orbitRateNote;
    const std::atomic<float>& orbitGap;
    const std::atomic<float>& orbitGapNote;
    const std::atomic<float>& orbitResonance;
    const std::atomic<float>& orbitPlay;
    const std::atomic<float>& haloGlow;
    const std::atomic<float>& haloDiffuse;
    const std::atomic<float>& haloBloom;
    const std::atomic<float>& haloBloomNote;
    const std::atomic<float>& haloTint;
    const std::atomic<float>& tideFlow;
    const std::atomic<float>& tideFlowNote;
    const std::atomic<float>& tideRate;
    const std::atomic<float>& tideRateNote;
    const std::atomic<float>& tideSwell;
    const std::atomic<float>& tideWaves;
    const std::atomic<float>& freezeMode;
    const std::atomic<float>& freezeStart;
    const std::atomic<float>& freezeLength;
    const std::atomic<float>& spread;
    const std::atomic<float>& jitter;
    const std::atomic<float>& range;
    const std::atomic<float>& rangeNote;
    const std::atomic<float>& roam;
    const std::atomic<float>& width;
    const std::atomic<float>& pan;
    const std::atomic<float>& monoLow;
    const std::atomic<float>& inLevel;
    const std::atomic<float>& outLevel;
    const std::atomic<float>& afterExpose;
    const std::atomic<float>& afterRate;
    const std::atomic<float>& afterRateNote;
    const std::atomic<float>& afterLinger;
    const std::atomic<float>& afterLingerNote;
    const std::atomic<float>& afterBlur;
    const std::atomic<float>& siftOn;
    const std::atomic<float>& siftAmount;
    const std::atomic<float>& siftTilt;
    const std::atomic<float>& siftSize;
    const std::atomic<float>& smearOn;
    const std::atomic<float>& smearAmount;
    const std::atomic<float>& smearLength;
    const std::atomic<float>& smearLengthNote;
    const std::atomic<float>& combOn;
    const std::atomic<float>& combFreq;
    const std::atomic<float>& combRing;
    const std::atomic<float>& combRingNote;
    const std::atomic<float>& combAmount;
    const std::atomic<float>& sinkOn;
    const std::atomic<float>& sinkCycle;
    const std::atomic<float>& sinkDepth;
    const std::atomic<float>& sinkTail;
    const std::atomic<float>& sinkTailNote;
    const std::atomic<float>& recastOn;
    const std::atomic<float>& recastMatter;
    const std::atomic<float>& recastAmount;
    const std::atomic<float>& recastNotes;
    const std::atomic<float>& recastBright;
    const std::atomic<float>& recastScale;
    const std::atomic<float>& recastKey;
    const std::atomic<float>& recastRetune;
    const std::atomic<float>& auroraOn;
    const std::atomic<float>& auroraWidth;
    const std::atomic<float>& auroraRate;
    const std::atomic<float>& cleanLowOn;
    const std::atomic<float>& cleanLow;
    std::array<LfoReader, 2> lfos;
};

} // namespace nebula
