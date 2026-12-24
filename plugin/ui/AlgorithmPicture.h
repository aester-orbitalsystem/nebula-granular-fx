#pragma once

#include "Light.h"
#include "Reading.h"
#include "SoftValue.h"

namespace nebula::ui
{

// What the ORBITAL algorithm in use does, in threads of light.
class AlgorithmPicture
{
public:
    // The controls whose values it shows.
    struct Controls
    {
        const ValueControl &reach, &wander, &radius, &glow, &diffuse, &bloom, &tint, &flow, &swell, &waves, &expose;
    };
    AlgorithmPicture (const Reading&, const Controls&);

    void advance (Algorithm chosen, bool synced);
    void draw (juce::Graphics&);
    static juce::Rectangle<float> areaOf (Algorithm);
    Algorithm shown() const { return algorithm; }   // the old one goes out before the new one appears

private:
    using Place = juce::Point<float>;
    void drawRibbons (float width, float height);
    void drawComets (float width, float height);
    void drawVeils (float width, float height);
    void drawSea (float width, float height);
    void drawPrints (float width, float height);
    void turnSatellites();
    void followImages();

    struct Print
    {
        afterimage::Picture image;
        fx::Bands form {};      // from 0 to 1
        float age = 0.0f;
        float visible = 0.0f;   // it comes and goes softly
        bool isThere = true;
    };
    void drawPrint (const Print&, float width, float height);

    const Reading& now;
    SoftControl reach, wander, radius, glow, diffuse, bloom, tint, flow, swell, waves, expose;
    SoftValue reachSeconds, flowSeconds;
    Algorithm algorithm = Algorithm::off;
    float visible = 1.0f;
    bool isSynced = false;
    // Where each satellite of ORBIT is on its way round, and how far it still is from there after a jump.
    std::array<float, orbit::numSatellites> angles {}, behind {};
    float lastCycle = 0.0f;
    Resonance lastResonance = Resonance::oneTwoFour;
    std::vector<Print> prints;
    float examples = 1.0f;      // before any sound, AFTERIMAGE shows what to expect
    Light light;
};

} // namespace nebula::ui
