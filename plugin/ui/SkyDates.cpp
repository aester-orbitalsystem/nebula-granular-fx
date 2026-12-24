#include "SkyDates.h"

#include <array>
#include <cmath>

namespace nebula::ui::sky
{

namespace
{
constexpr double degree = juce::MathConstants<double>::pi / 180.0;

double daysSince2000 (juce::Time t) { return static_cast<double> (t.toMilliseconds()) / 86400000.0 - 10957.5; }

double wrap (double degrees) { return degrees - 360.0 * std::floor (degrees / 360.0); }

// From the working list of the International Meteor Organization for 2027: the Sun's longitude at the peak, how many degrees
// before and after it the shower is active (a degree is about a day), and how many meteors an hour a perfect sky shows then.
struct Shower { double peak, before, after; float hourly; const char* name; const char* line; };
constexpr std::array showers {
    Shower { 283.15, 7.3, 9.0, 80.0f, "Quadrantids", "Dust from 2003 EH1, which may be a comet that has gone out." },   // 28 December to 12 January
    Shower { 32.32, 8.9, 7.7, 18.0f, "Lyrids", "Dust from comet Thatcher, seen for more than 2,600 years." },   // 14 to 30 April
    Shower { 140.0, 26.2, 11.2, 110.0f, "Perseids", "Dust left by comet Swift-Tuttle, burning up as Earth crosses it." },   // 17 July to 24 August
    Shower { 208.0, 19.8, 17.0, 20.0f, "Orionids", "Dust left by Halley's Comet." },   // 2 October to 7 November
    Shower { 235.27, 12.3, 12.9, 15.0f, "Leonids", "Dust from comet Tempel-Tuttle, among the fastest of all." },   // 6 to 30 November
    Shower { 262.2, 11.0, 6.3, 150.0f, "Geminids", "Dust from Phaethon, an asteroid that behaves like a comet." },   // 4 to 20 December
    Shower { 270.7, 6.3, 3.9, 10.0f, "Ursids", "Dust from comet Tuttle, around the winter solstice." },   // 17 to 26 December
};

double wrapped (double degrees) { return wrap (degrees + 180.0) - 180.0; }

// How many stars of this shower one loading gets on average.
float starsFrom (const Shower& s, double sun)
{
    const double from = wrapped (sun - s.peak), far = juce::jmax (0.0, std::abs (from) - 0.5);   // the whole night of the peak counts
    const double there = juce::jmax (0.0, 1.0 - far / ((from < 0.0 ? s.before : s.after) - 0.5));
    return 0.1f * s.hourly * static_cast<float> (there * there * there);
}

bool isDay (juce::Time t, int day, int month) { return t.getDayOfMonth() == day && t.getMonth() == month - 1; }
}

double sunLongitudeOfDate (juce::Time t)
{
    const double days = daysSince2000 (t), anomaly = (357.528 + 0.9856003 * days) * degree;
    return wrap (280.460 + 0.9856474 * days + 1.915 * std::sin (anomaly) + 0.020 * std::sin (2.0 * anomaly));
}

double sunLongitude (juce::Time t) { return wrap (sunLongitudeOfDate (t) - 0.000038247 * daysSince2000 (t)); }

float starsExpected (juce::Time t)
{
    float all = 0.0f;
    for (const auto& s : showers)
        all += starsFrom (s, sunLongitude (t));
    return all;
}

int drawStars (juce::Time t, juce::Random& random)
{
    // Poisson: each star comes by itself, as in the sky.
    int stars = 0;
    for (double left = std::exp (-static_cast<double> (starsExpected (t))), product = random.nextDouble(); product > left && stars < 30; product *= random.nextDouble())
        ++stars;
    return stars > 0 ? stars : random.nextInt (50) == 0 ? 1 : 0;
}

visual::Visitors visitors (juce::Time t)
{
    visual::Visitors v;
    v.heart = isDay (t, 4, 7) ? 1.0f : 0.0f;    // 1054, the supernova that left the Crab nebula
    v.ring = isDay (t, 23, 2) ? 1.0f : 0.0f;    // 1987, the supernova with the rings

    // The day a season begins, the light leans: towards one side in March, up in June, the other side in September, down in December.
    const juce::Time morning { t.getYear(), t.getMonth(), t.getDayOfMonth(), 0, 0 };
    const auto quarter = [] (juce::Time when) { return static_cast<int> (sunLongitudeOfDate (when) / 90.0); };
    if (const int now = quarter (morning + juce::RelativeTime::days (1.0)); now != quarter (morning))
    {
        constexpr std::array<std::array<float, 2>, 4> sides { { { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 1.0f, 0.0f }, { 0.0f, -1.0f } } };
        v.leanX = sides[static_cast<std::size_t> (now)][0];
        v.leanY = sides[static_cast<std::size_t> (now)][1];
    }

    // Halley's comet, to the eye from 20 June to 30 August 2061, closest to the Sun on 28 July.
    if (t.getYear() == 2061)
    {
        const double days = (t - juce::Time { 2061, 6, 28, 12, 0 }).inDays(), part = 1.0 - std::abs (days) / (days < 0.0 ? 38.5 : 33.5);
        if (part > 0.0)
            v.comet = 0.4f + 0.6f * static_cast<float> (part);
    }
    return v;
}

bool hasColours (juce::Time t) { return isDay (t, 20, 10); }

Words wordsOfShower (juce::Time t)
{
    Words w;
    float most = 0.05f;   // with fewer than that, a star is more likely a usual one
    for (std::size_t i = 0; i < showers.size(); ++i)
        if (const float stars = starsFrom (showers[i], sunLongitude (t)); stars > most)
        {
            most = stars;
            w = { showers[i].name, showers[i].line, static_cast<int> (i) };
        }
    return w;
}

Words wordsOf (juce::Time t, const visual::Visitors& seen)
{
    const auto today = visitors (t);
    if (today.heart > 0.0f && seen.heart > 0.35f)
        return { "Supernova of 1054", "A new star shone in daylight on this day. It left the Crab Nebula.", 10 };
    if (today.ring > 0.0f && seen.ring > 0.7f)
        return { "Supernova 1987A", "Its light reached us on this day in 1987. A ring of gas still glows around it.", 11 };
    if (today.comet > 0.0f && seen.comet > 0.1f)
        return { "Halley's Comet", "Back after 75 years. It was last here in 1986.", 12 };
    if (today.leanX != 0.0f && std::abs (seen.leanX) > 0.6f)
        return { "Equinox", "Day and night last almost the same everywhere.", 13 };
    if (today.leanY > 0.0f && seen.leanY > 0.6f)
        return { "Solstice", "The longest day of the year in the north.", 14 };
    if (today.leanY < 0.0f && seen.leanY < -0.6f)
        return { "Solstice", "The longest night of the year in the north.", 15 };
    return {};
}

} // namespace nebula::ui::sky
