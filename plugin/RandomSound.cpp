#include "RandomSound.h"

namespace nebula
{

namespace
{
constexpr const char* randomName = "Random";
constexpr std::array<const char*, 9> kept { "inLevel", "outLevel", "mix", "pitch", "sync", "monoLow", "recastScale", "recastKey", "recastRetune" };

struct Draw
{
    juce::Random& random;
    juce::NamedValueSet& values;
    const Preset& now;
    const Locks& locks;

    juce::String current (const juce::String& name) const { return now.values[name].toString(); }

    bool chance (double part) { return random.nextDouble() < part; }
    double between (double low, double high) { return low + (high - low) * random.nextDouble(); }
    // The same chance for each octave, for times and frequencies.
    double even (double low, double high) { return low * std::pow (high / low, random.nextDouble()); }
    const char* oneOf (std::initializer_list<const char*> choices) { return choices.begin()[random.nextInt (static_cast<int> (choices.size()))]; }

    void set (const char* name, double value) { values.set (name, std::round (value * 100.0) / 100.0); }
    void choose (const char* name, std::initializer_list<const char*> choices) { values.set (name, oneOf (choices)); }
    void turnOn (const char* name) { values.set (name, true); }
};

using Targets = std::vector<ModTarget>;

// Grains that always overlap, so that no draw is full of holes. RANGE spreads them over the recording: many long grains
// that read the same moment add up, and would make some draws much louder than others.
void drawGrains (Draw& d, Targets& targets)
{
    d.set ("size", d.even (50.0, 450.0));
    d.set ("density", d.even (5.0, 16.0));
    d.set ("range", d.even (80.0, 500.0));
    d.choose ("rangeNote", { "1/16", "1/8" });
    d.set ("position", d.even (20.0, 700.0));
    // A long grain that starts often is much louder than a short one that starts seldom, so the two go together.
    const bool keepsDensity = d.locks.has ("density"), isDense = d.current ("densityNote") == "1/32";
    const juce::String size = d.locks.has ("size") ? d.current ("sizeNote")
                              : ! keepsDensity     ? d.oneOf ({ "1/16", "1/8", "1/8D", "1/4" })
                              : isDense            ? d.oneOf ({ "1/16", "1/8", "1/8D" })
                                                   : d.oneOf ({ "1/8", "1/8D", "1/4" });
    d.values.set ("sizeNote", size);
    if (size == "1/16")
        d.choose ("densityNote", { "1/32" });
    else if (size == "1/4")
        d.choose ("densityNote", { "1/16", "1/16T" });
    else
        d.choose ("densityNote", { "1/32", "1/16", "1/16T" });
    d.choose ("positionNote", { "0", "1/16", "1/8", "1/4" });
    d.set ("texture", d.between (0.0, 20.0));
    d.set ("shape", d.between (-60.0, 40.0));
    d.set ("spread", d.between (0.0, 60.0));
    d.set ("jitter", d.between (0.0, 25.0));
    d.set ("width", d.between (100.0, 140.0));
    if (d.chance (0.25))
        d.set ("reverse", d.between (20.0, 60.0));
    if (d.chance (0.2))
    {
        d.set ("stretch", d.between (10.0, 25.0));
        d.set ("stretchTime", d.even (800.0, 3000.0));
    }
    targets.insert (targets.end(), { ModTarget::position, ModTarget::range, ModTarget::shape, ModTarget::spread });
}

// What can be locked of an algorithm or an effect, by the start of the names of its settings.
juce::StringArray settingsOf (const juce::String& algorithmOrEffect)
{
    const auto prefix = algorithmOrEffect == "Afterimage" ? juce::String { "after" } : algorithmOrEffect.toLowerCase();
    juce::StringArray ids;
    if (algorithmOrEffect != "Off")
        for (const auto& id : Locks::everything())
            if (id.startsWith (prefix))
                ids.add (id);
    return ids;
}

void drawAlgorithm (Draw& d, Targets& targets)
{
    const auto before = d.current ("algorithm");
    const bool isKept = d.locks.has ("algorithm") || std::ranges::any_of (settingsOf (before), [&] (const auto& id) { return d.locks.has (id); });
    const juce::String algorithm = isKept ? before : juce::String { d.oneOf ({ "Off", "Drift", "Orbit", "Halo", "Tide", "Afterimage" }) };
    d.values.set ("algorithm", algorithm);
    if (algorithm != "Afterimage" && d.chance (0.3))   // the images already keep the past, and both together pile up
        d.set ("memory", d.between (15.0, 40.0));
    if (algorithm == "Drift")
    {
        d.set ("driftReach", d.even (120.0, 1400.0));
        d.choose ("driftReachNote", { "1/16", "1/8", "1/4" });
        d.set ("driftRate", d.even (0.05, 0.5));
        d.choose ("driftRateNote", { "1 BAR", "2 BARS", "4 BARS" });
        d.set ("driftWander", d.between (30.0, 100.0));
        targets.insert (targets.end(), { ModTarget::reach, ModTarget::driftRate });
    }
    else if (algorithm == "Orbit")
    {
        d.set ("orbitRadius", d.between (45.0, 100.0));
        d.set ("orbitRate", d.even (0.04, 0.6));
        d.choose ("orbitRateNote", { "1 BAR", "2 BARS", "4 BARS" });
        d.set ("orbitGap", d.even (60.0, 700.0));
        d.choose ("orbitGapNote", { "1/16", "1/8", "1/8D" });
        d.choose ("orbitResonance", { "1:1:1", "1:2:4", "2:3:4" });
        d.choose ("orbitPlay", { "3-3-2", "All 3" });
        targets.insert (targets.end(), { ModTarget::radius, ModTarget::orbitRate });
    }
    else if (algorithm == "Halo")
    {
        d.set ("haloGlow", d.between (35.0, 75.0));
        d.set ("haloDiffuse", d.between (5.0, 45.0));
        d.set ("haloBloom", d.even (700.0, 9000.0));
        d.choose ("haloBloomNote", { "1/2", "1 BAR", "2 BARS" });
        d.set ("haloTint", d.between (-35.0, 30.0));
        targets.insert (targets.end(), { ModTarget::glow, ModTarget::tint });
    }
    else if (algorithm == "Tide")
    {
        d.set ("tideFlow", d.even (100.0, 1000.0));
        d.choose ("tideFlowNote", { "1/16", "1/8", "1/4" });
        d.set ("tideRate", d.even (0.05, 0.6));
        d.choose ("tideRateNote", { "1/2", "1 BAR", "2 BARS" });
        d.set ("tideSwell", d.between (25.0, 80.0));
        d.set ("tideWaves", d.even (0.7, 3.0));
        targets.insert (targets.end(), { ModTarget::flow, ModTarget::waves });
    }
    else if (algorithm == "Afterimage")
    {
        d.set ("afterExpose", d.between (30.0, 55.0));
        d.set ("afterRate", d.even (0.4, 2.0));
        d.choose ("afterRateNote", { "1/4", "1/4D", "1/2" });
        d.set ("afterLinger", d.even (1500.0, 8000.0));
        d.choose ("afterLingerNote", { "1/2", "1 BAR", "2 BARS" });
        d.set ("afterBlur", d.between (10.0, 80.0));
        targets.insert (targets.end(), { ModTarget::blur, ModTarget::expose });
    }
}

void drawEffect (Draw& d, const juce::String& effect, Targets& targets)
{
    d.turnOn ((effect + "On").toRawUTF8());
    if (effect == "sift")
    {
        d.set ("siftAmount", d.between (35.0, 65.0));
        d.set ("siftTilt", d.between (-30.0, 45.0));
        d.choose ("siftSize", { "512", "1024", "2048" });
        targets.insert (targets.end(), { ModTarget::siftTilt, ModTarget::siftAmount });
    }
    else if (effect == "smear")
    {
        d.set ("smearAmount", d.between (35.0, 85.0));
        d.set ("smearLength", d.even (400.0, 3000.0));
        d.choose ("smearLengthNote", { "1/4", "1/2", "1 BAR" });
        targets.push_back (ModTarget::smearAmount);
    }
    else if (effect == "aurora")
    {
        d.set ("auroraWidth", d.between (45.0, 100.0));
        d.set ("auroraRate", d.between (10.0, 60.0));
        targets.insert (targets.end(), { ModTarget::auroraWidth, ModTarget::auroraRate });
    }
    else if (effect == "recast")
    {
        d.choose ("recastMatter", { "SINE", "ORGAN", "SAW", "SQUARE" });
        d.set ("recastAmount", d.between (40.0, 90.0));
        d.set ("recastNotes", 4 + d.random.nextInt (4));
        d.set ("recastBright", d.between (30.0, 60.0));
        targets.insert (targets.end(), { ModTarget::recastBright, ModTarget::recastAmount });
    }
    else if (effect == "comb")
    {
        d.set ("combFreq", d.even (55.0, 330.0));
        d.set ("combRing", d.even (80.0, 700.0));
        d.choose ("combRingNote", { "1/16", "1/8", "1/4" });
        d.set ("combAmount", d.between (15.0, 30.0));
        targets.push_back (ModTarget::combRing);
    }
    else
    {
        d.choose ("sinkCycle", { "2 BARS", "4 BARS", "8 BARS" });
        d.set ("sinkDepth", d.between (0.5, 3.0));
        d.set ("sinkTail", d.even (800.0, 6000.0));
        d.choose ("sinkTailNote", { "1/2", "1 BAR", "2 BARS" });
    }
}

// None, one or two effects. The two that change the notes the most, COMB and SINK, come less often and stay gentle.
void drawEffects (Draw& d, Targets& targets)
{
    std::vector<juce::String> effects { "sift", "sift", "smear", "smear", "aurora", "aurora", "recast", "recast", "comb", "sink" };
    const auto leaveOut = [&] (const juce::String& effect) { effects.erase (std::remove (effects.begin(), effects.end(), effect), effects.end()); };
    const double count = d.random.nextDouble();
    int left = count < 0.3 ? 0 : count < 0.7 ? 1 : 2;
    // One that has a lock stays on, or off.
    for (const auto* effect : { "sift", "smear", "aurora", "recast", "comb", "sink" })
        if (std::ranges::any_of (settingsOf (effect), [&] (const auto& id) { return d.locks.has (id); }))
        {
            leaveOut (effect);
            if (! static_cast<bool> (d.now.values[juce::String (effect) + "On"]))
                continue;
            drawEffect (d, effect, targets);
            --left;
        }
    for (; left > 0 && ! effects.empty(); --left)
    {
        const auto effect = effects[static_cast<std::size_t> (d.random.nextInt (static_cast<int> (effects.size())))];
        leaveOut (effect);
        drawEffect (d, effect, targets);
    }
}

// One LFO or two, each on up to three settings that are in use.
LfoAmounts drawMovement (Draw& d, Targets targets)
{
    LfoAmounts amounts;
    for (int lfo = 0; lfo < (d.chance (0.5) ? 2 : 1); ++lfo)
    {
        const auto name = "lfo" + juce::String (lfo + 1);
        const auto called = [&] (const char* part) { return name + part; };
        d.choose (called ("Bank").toRawUTF8(), { "Basic", "Breath", "Hills", "Float", "Float", "Chaos", "Eclipse", "Spiral", "Bounce", "Leaps" });
        d.set (called ("Rate").toRawUTF8(), d.even (0.04, 0.6));
        d.choose (called ("RateNote").toRawUTF8(), { "1/2", "1 BAR", "2 BARS", "4 BARS" });
        d.set (called ("Depth").toRawUTF8(), 100.0);
        d.set (called ("Wild").toRawUTF8(), d.between (40.0, 80.0));
        for (int left = 1 + d.random.nextInt (3); left > 0 && ! targets.empty(); --left)
        {
            const auto place = targets.begin() + d.random.nextInt (static_cast<int> (targets.size()));
            amounts.set (lfo, *place, static_cast<float> ((d.chance (0.5) ? 1 : -1) * 0.01 * (10 + d.random.nextInt (26))));
            targets.erase (place);
        }
    }
    return amounts;
}

// Puts back what is locked.
void keepLocked (Preset& sound, const Preset& now, const Locks& locks)
{
    const auto keep = [&] (const juce::Identifier& id) { if (const auto* value = now.values.getVarPointer (id)) sound.values.set (id, *value); };
    // An effect with every setting locked keeps its lists too.
    juce::StringArray whole;
    for (const auto* effect : { "sift", "smear", "aurora", "recast", "comb", "sink" })
        if (locks.hasAll (settingsOf (effect)))
            whole.add (effect);
    const auto before = now.connections.value_or (LfoAmounts {});
    const bool keepsMovement = locks.has (Locks::movement);
    std::array<bool, numLfos> keepsLfo {};
    if (keepsMovement)
        sound.connections = before;
    for (int lfo = 0; lfo < numLfos; ++lfo)
        for (std::size_t t = 1; t < numModTargets; ++t)
            if (const auto target = static_cast<ModTarget> (t); before.get (lfo, target).has_value() && locks.has (parameterOf (target)))
            {
                keepsLfo[static_cast<std::size_t> (lfo)] = true;
                sound.connections->set (lfo, target, before.get (lfo, target));
            }
    for (const auto& value : now.values)
    {
        const auto name = value.name.toString();
        const auto setting = name.endsWith ("Note") ? name.dropLastCharacters (4) : name;
        if (locks.has (setting) || std::ranges::any_of (whole, [&] (const auto& effect) { return name.startsWith (effect); }))
            keep (value.name);
        for (int lfo = 0; lfo < numLfos; ++lfo)
            if (name.startsWith ("lfo" + juce::String (lfo + 1)) && (keepsLfo[static_cast<std::size_t> (lfo)] || (keepsMovement && ! (Locks::canLock (setting) && sound.values.contains (value.name)))))
                keep (value.name);
    }
    for (const auto* name : kept)
        keep (name);
}
}

Preset randomSound (const Preset& now, const Locks& locks, juce::Random& random)
{
    Preset sound { .name = randomName, .artist = {}, .group = {}, .values = {}, .file = {} };
    Draw draw { random, sound.values, now, locks };
    Targets targets;
    drawGrains (draw, targets);
    drawAlgorithm (draw, targets);
    drawEffects (draw, targets);
    std::erase_if (targets, [&] (ModTarget t) { return locks.has (parameterOf (t)); });
    sound.connections = drawMovement (draw, targets);
    keepLocked (sound, now, locks);
    return sound;
}

bool isRandomSound (const Preset& preset) { return preset.isFactory() && preset.name == randomName; }

} // namespace nebula
