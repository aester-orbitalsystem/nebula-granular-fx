#include "NebulaProcessor.h"
#include "ui/AlgorithmPicture.h"
#include "ui/Controls.h"

#include <doctest.h>

using namespace nebula;
using namespace nebula::ui;

namespace
{
// The light along a path of points, without the glow.
juce::Image drawn (const std::vector<juce::Point<float>>& path, const Light::Widths& widths = { 4.0f, 0.0f, 0.0f })
{
    juce::Image image (juce::Image::ARGB, 128, 128, true, juce::SoftwareImageType());
    juce::Graphics g (image);
    Light light;
    light.open (g, 100.0f, 100.0f);
    std::vector<Light::Point> points;
    for (const auto& at : path)
        points.push_back ({ at, { 100.0f, 100.0f, 100.0f }, { 0.5f, 0.0f, 0.0f } });
    light.addThread (points, widths);
    light.show (g, { 14.0f, 14.0f, 100.0f, 100.0f }, false);
    return image;
}

double lightOf (const juce::Image& image)
{
    double sum = 0.0;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            sum += image.getPixelAt (x, y).getFloatAlpha();
    return sum;
}

std::vector<juce::Point<float>> circle (int pieces)
{
    std::vector<juce::Point<float>> points;
    for (int i = 0; i <= pieces; ++i)
    {
        const float angle = juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (pieces);
        points.push_back ({ 50.0f + 40.0f * std::cos (angle), 50.0f + 40.0f * std::sin (angle) });
    }
    return points;
}
}

TEST_CASE ("a thread shines evenly in every direction and around its corners")
{
    for (const float angle : { 0.0f, 0.4f, 0.785f, 1.2f, 1.571f, 2.5f, 4.0f })
    {
        const juce::Point direction { std::cos (angle), std::sin (angle) };
        const juce::Point middle { 50.0f, 50.0f };
        CHECK (lightOf (drawn ({ middle - direction * 30.0f, middle, middle + direction * 30.0f })) == doctest::Approx (60.0 * 4.0 * 0.5).epsilon (0.03));
    }
    const auto ring = drawn (circle (54));
    CHECK (lightOf (ring) == doctest::Approx (juce::MathConstants<double>::twoPi * 40.0 * 4.0 * 0.5).epsilon (0.03));
    // No pixel in the middle of the line is dark or lit twice.
    for (int i = 0; i < 720; ++i)
    {
        const double angle = juce::MathConstants<double>::twoPi * (i + 0.5) / 720.0;
        const auto pixel = ring.getPixelAt (static_cast<int> (64.0 + 39.95 * std::cos (angle)), static_cast<int> (64.0 + 39.95 * std::sin (angle)));
        CHECK (pixel.getFloatAlpha() == doctest::Approx (0.5).epsilon (0.03));
    }
}

TEST_CASE ("a thread adds its light where it crosses itself, may stop on one place and may leave the picture")
{
    const auto cross = drawn ({ { 20.0f, 50.0f }, { 80.0f, 50.0f }, { 80.0f, 80.0f }, { 50.0f, 80.0f }, { 50.0f, 20.0f } });
    CHECK (cross.getPixelAt (64, 64).getFloatAlpha() > 0.95f);
    CHECK (cross.getPixelAt (44, 64).getFloatAlpha() == doctest::Approx (0.5).epsilon (0.05));
    CHECK (lightOf (drawn ({ { 50.0f, 50.0f }, { 50.0f, 50.0f }, { 50.0f, 50.0f } })) == 0.0);
    CHECK (lightOf (drawn ({ { -500.0f, 50.0f }, { 900.0f, 60.0f }, { 50.0f, 900.0f } })) > 0.0);
    CHECK (lightOf (drawn ({ { 50.0f, 50.0f } })) == 0.0);
    CHECK (lightOf (drawn ({})) == 0.0);
}

TEST_CASE ("a picture glides to where a control is, but follows an LFO")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    NebulaProcessor processor;
    auto& parameter = processor.parameter (id::orbitRadius);
    Knob knob ("RADIUS", parameter, {}, {});
    SoftControl soft (knob);
    parameter.setValueNotifyingHost (0.2f);
    soft.advance (0.03f);
    CHECK (soft.now() == doctest::Approx (0.2f).epsilon (0.01));   // the first time it is just there

    parameter.setValueNotifyingHost (1.0f);
    soft.advance (0.03f);
    CHECK (soft.now() < 0.35f);
    for (int i = 0; i < 20; ++i)
        soft.advance (0.03f);
    CHECK (soft.now() > 0.98f);

    knob.showLive (0.5f);
    for (int i = 0; i < 4; ++i)
        soft.advance (0.03f);
    CHECK (soft.now() < 0.55f);
}

TEST_CASE ("one algorithm's picture goes out before the next one appears, and all of them draw at any setting")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    NebulaProcessor processor;
    std::vector<std::unique_ptr<Knob>> knobs;
    for (const auto* name : { &id::driftReach, &id::driftWander, &id::orbitRadius, &id::haloGlow, &id::haloDiffuse, &id::haloBloom, &id::haloTint, &id::tideFlow, &id::tideSwell, &id::tideWaves, &id::afterExpose })
        knobs.push_back (std::make_unique<Knob> ("", processor.parameter (*name), Knob::Format {}, Knob::Style {}));
    Reading reading;
    reading.seconds = 0.03f;
    AlgorithmPicture picture (reading, { *knobs[0], *knobs[1], *knobs[2], *knobs[3], *knobs[4], *knobs[5], *knobs[6], *knobs[7], *knobs[8], *knobs[9], *knobs[10] });
    const auto light = [&]
    {
        juce::Image image (juce::Image::ARGB, 409, 328, true, juce::SoftwareImageType());
        juce::Graphics g (image);
        picture.draw (g);
        return lightOf (image);
    };
    CHECK (light() == 0.0);

    auto levels = fx::noBands;
    levels[4] = levels[12] = levels[20] = -20.0f;
    reading.presence = reading.overall = 1.0f;
    reading.images[0] = { -0.5f, 1.0f, 0.0f, 1.0f };
    reading.images[1] = { 0.5f, 0.4f, 0.6f, 2.0f };
    reading.forms.fill (levels);
    reading.algorithm.reachSeconds = 4.0f;
    reading.algorithm.flowSeconds = 2.0f;
    for (int i = 0; i < 100; ++i)
    {
        reading.bands.advance (levels, 0.03f);
        for (auto& satellite : reading.satellites)
            satellite.advance (levels, 0.03f);
    }
    const auto settle = [&] (Algorithm a) { for (int i = 0; i < 30; ++i) picture.advance (a, false); };
    for (const float place : { 0.0f, 0.5f, 1.0f })
        for (const auto a : { Algorithm::drift, Algorithm::orbit, Algorithm::halo, Algorithm::tide, Algorithm::afterimage })
        {
            for (const auto& knob : knobs)
                knob->parameter().setValueNotifyingHost (place);
            settle (a);
            CHECK (picture.shown() == a);
            const bool isHidden = a == Algorithm::afterimage && place <= 0.0f;   // EXPOSE at 0 makes no images
            CHECK ((light() > 100.0) != isHidden);
        }

    settle (Algorithm::drift);
    const double before = light();
    picture.advance (Algorithm::tide, false);
    CHECK (picture.shown() == Algorithm::drift);
    CHECK (light() < 0.8 * before);
    for (int i = 0; i < 4; ++i)
        picture.advance (Algorithm::tide, false);
    CHECK (picture.shown() == Algorithm::tide);
    settle (Algorithm::off);
    CHECK (light() == 0.0);
}
