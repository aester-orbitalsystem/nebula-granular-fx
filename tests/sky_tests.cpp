#include "ui/NebulaOpening.h"
#include "ui/SkyCaption.h"
#include "ui/Theme.h"

#include <doctest.h>

#include <algorithm>
#include <vector>

using namespace nebula;
using namespace nebula::ui;

namespace
{
juce::Time utc (int year, int month, int day, int hour, int minute = 0) { return { year, month - 1, day, hour, minute, 0, 0, false }; }
juce::Time noon (int year, int month, int day) { return { year, month - 1, day, 12, 0 }; }
bool isQuiet (const visual::Visitors& v) { return v.heart == 0.0f && v.ring == 0.0f && v.comet == 0.0f && v.leanX == 0.0f && v.leanY == 0.0f; }
}

TEST_CASE ("meteor showers peak when astronomers say")
{
    // From the 2027 calendar of the International Meteor Organization.
    CHECK (sky::sunLongitude (utc (2027, 1, 4, 3, 25)) == doctest::Approx (283.15).epsilon (0.0002));
    CHECK (sky::sunLongitude (utc (2027, 4, 23, 1, 40)) == doctest::Approx (32.32).epsilon (0.001));
    CHECK (sky::sunLongitude (utc (2027, 8, 13, 8)) == doctest::Approx (140.0).epsilon (0.0003));
    CHECK (sky::sunLongitude (utc (2027, 12, 14, 20)) == doctest::Approx (262.2).epsilon (0.0002));
    CHECK (sky::sunLongitude (utc (2027, 12, 23, 4)) == doctest::Approx (270.7).epsilon (0.0002));
}

TEST_CASE ("shooting stars grow less rare until a peak, then rarer again")
{
    for (const int year : { 2026, 2028, 2035 })
    {
        for (int day = 18; day < 31; ++day)
            CHECK (sky::starsExpected (noon (year, 7, day + 1)) > sky::starsExpected (noon (year, 7, day)));
        for (int day = 1; day < 12; ++day)
            CHECK (sky::starsExpected (noon (year, 8, day + 1)) > sky::starsExpected (noon (year, 8, day)));
        for (int day = 14; day < 23; ++day)
            CHECK (sky::starsExpected (noon (year, 8, day + 1)) < sky::starsExpected (noon (year, 8, day)));
        // The night of the peak, as seen from France.
        CHECK (sky::starsExpected (utc (year, 8, 12, 22)) > 10.0f);
        CHECK (sky::starsExpected (utc (year, 12, 13, 22)) > 12.0f);
        CHECK (sky::starsExpected (utc (year, 1, 3, 22)) > 5.0f);
        for (const auto& [month, day] : { std::pair { 4, 22 }, { 10, 21 }, { 11, 17 }, { 12, 22 } })
        {
            CHECK (sky::starsExpected (utc (year, month, day, 22)) > 0.9f);
            CHECK (sky::starsExpected (utc (year, month, day, 22)) < 3.0f);
        }
        for (const auto& [month, day] : { std::pair { 2, 10 }, { 3, 15 }, { 5, 20 }, { 6, 25 }, { 9, 10 } })
            CHECK (sky::starsExpected (noon (year, month, day)) == 0.0f);
    }
}

TEST_CASE ("one loading gets one star in 50 on usual days, and many at the great peaks")
{
    juce::Random random { 7 };
    const auto draw = [&random] (juce::Time when)
    {
        std::vector<int> all (20000);
        for (int& n : all)
            n = sky::drawStars (when, random);
        return all;
    };
    const auto share = [] (const std::vector<int>& all, int least) { return static_cast<double> (std::count_if (all.begin(), all.end(), [least] (int n) { return n >= least; })) / static_cast<double> (all.size()); };
    const auto usual = draw (noon (2027, 6, 5));
    CHECK (share (usual, 1) == doctest::Approx (0.02).epsilon (0.2));
    CHECK (share (usual, 2) == 0.0);
    for (const auto when : { utc (2027, 8, 12, 22), utc (2027, 12, 13, 22) })
    {
        CHECK (share (draw (when), 3) > 0.99);
        CHECK (share (draw (when), 30) < 0.01);
    }
    CHECK (share (draw (utc (2027, 10, 21, 22)), 1) > 0.75);
}

TEST_CASE ("after a star the sky stays empty for a while")
{
    for (int i = 0; i < 200; ++i)
    {
        StarWait wait;
        wait.passed();
        float seconds = 0.1f;
        while (! wait.advance (0.1f, true))
            seconds += 0.1f;
        CHECK (seconds > 10.8f);
        CHECK (seconds < 128.5f);
    }
}

TEST_CASE ("each visitor of the calendar comes on its days only")
{
    CHECK (sky::visitors (noon (2027, 7, 4)).heart == 1.0f);
    CHECK (sky::visitors (noon (2027, 2, 23)).ring == 1.0f);
    CHECK (sky::visitors (noon (2027, 3, 20)).leanX == -1.0f);
    CHECK (sky::visitors (noon (2027, 6, 21)).leanY == 1.0f);
    CHECK (sky::visitors (noon (2027, 9, 23)).leanX == 1.0f);
    CHECK (sky::visitors (noon (2027, 12, 22)).leanY == -1.0f);

    // Four days a year begin a season, and nothing else comes before 2061.
    for (int year = 2026; year <= 2062; ++year)
    {
        int days = 0, leaning = 0, comets = 0;
        for (auto t = noon (year, 1, 1); t.getYear() == year; t += juce::RelativeTime::days (1.0))
        {
            const auto v = sky::visitors (t);
            days += isQuiet (v) ? 0 : 1;
            leaning += v.leanX != 0.0f || v.leanY != 0.0f ? 1 : 0;
            comets += v.comet > 0.0f ? 1 : 0;
        }
        CHECK (leaning == 4);
        CHECK (comets == (year == 2061 ? 72 : 0));
        if (year != 2061)
            CHECK (days == 6);
    }
    CHECK (sky::visitors (noon (2061, 7, 28)).comet > 0.99f);
    CHECK (sky::visitors (noon (2061, 6, 19)).comet == 0.0f);
    CHECK (sky::visitors (noon (2061, 6, 20)).comet > 0.0f);
    CHECK (sky::visitors (noon (2061, 8, 30)).comet > 0.0f);
    CHECK (sky::visitors (noon (2061, 8, 31)).comet == 0.0f);
}

TEST_CASE ("what can be seen has a name, and nothing has one before it can be seen")
{
    CHECK (juce::String (sky::wordsOfShower (utc (2027, 8, 12, 22)).name) == "Perseids");
    CHECK (juce::String (sky::wordsOfShower (utc (2027, 12, 13, 22)).name) == "Geminids");
    CHECK (juce::String (sky::wordsOfShower (utc (2027, 12, 22, 22)).name) == "Ursids");
    CHECK (sky::wordsOfShower (noon (2027, 6, 5)).name == nullptr);
    const visual::Visitors all { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    CHECK (juce::String (sky::wordsOf (noon (2027, 7, 4), all).name) == "Supernova of 1054");
    CHECK (juce::String (sky::wordsOf (noon (2027, 2, 23), all).name) == "Supernova 1987A");
    CHECK (juce::String (sky::wordsOf (noon (2061, 7, 28), all).name) == "Halley's Comet");
    CHECK (juce::String (sky::wordsOf (noon (2027, 9, 23), all).name) == "Equinox");
    std::uint32_t numbers = 0;
    for (auto t = noon (2060, 1, 1); t.getYear() < 2062; t += juce::RelativeTime::days (1.0))
    {
        CHECK (sky::wordsOf (t, {}).name == nullptr);
        for (const auto& w : { sky::wordsOfShower (t), sky::wordsOf (t, all), sky::wordsOf (t, { 1.0f, 1.0f, 1.0f, 1.0f, -1.0f }) })
            if (w.name != nullptr)
            {
                numbers |= 1u << w.number;
                CHECK (juce::GlyphArrangement::getStringWidth (textFont (15.0f, 0.02f), w.line) < 630.0f);
            }
    }
    CHECK (numbers == 0b1111110001111111u);
}

TEST_CASE ("a caption comes, stays long enough to be read, and goes")
{
    SkyCaption caption;
    caption.advance (1.0f);
    CHECK (caption.opacity() == 0.0f);
    caption.say (sky::wordsOfShower (utc (2027, 8, 12, 22)));
    float full = 0.0f;
    for (int i = 0; i < 200; ++i)
    {
        caption.advance (0.1f);
        full += caption.opacity() > 0.99f ? 0.1f : 0.0f;
    }
    CHECK (full > 8.5f);
    CHECK_FALSE (caption.isSpeaking());
    CHECK (caption.opacity() == 0.0f);
}

TEST_CASE ("the star in the caption's place swells and sinks")
{
    SkyCaption caption;
    caption.setSize (640, 60);
    const auto light = [&caption]
    {
        juce::Image picture { juce::Image::ARGB, 640, 60, true, juce::SoftwareImageType() };
        juce::Graphics g { picture };
        caption.paint (g);
        int sum = 0;
        for (int x = 0; x < 60; ++x)
            sum += picture.getPixelAt (x, 30).getAlpha();
        return sum;
    };
    CHECK (light() == 0);
    caption.setBreathing (true);
    for (int i = 0; i < 100; ++i)
        caption.advance (0.05f);
    int least = 1 << 20, most = 0;
    for (int i = 0; i < 140; ++i)
    {
        caption.advance (0.05f);
        least = std::min (least, light());
        most = std::max (most, light());
    }
    CHECK (least > 200);
    CHECK (most > least * 3 / 2);
    caption.setBreathing (false);
    for (int i = 0; i < 100; ++i)
        caption.advance (0.05f);
    CHECK (light() == 0);
}
