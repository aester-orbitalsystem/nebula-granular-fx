#include "AlgorithmPicture.h"

namespace nebula::ui
{

namespace
{
constexpr float pi = juce::MathConstants<float>::pi, twoPi = juce::MathConstants<float>::twoPi;
constexpr int numBands = fx::numBands;
constexpr Light::Colour violet { 150.0f, 104.0f, 255.0f }, white { 240.0f, 232.0f, 255.0f };

float eased (float x)
{
    x = juce::jlimit (0.0f, 1.0f, x);
    return x * x * (3.0f - 2.0f * x);
}
float number (int i) { return static_cast<float> (i); }
}

AlgorithmPicture::AlgorithmPicture (const Reading& reading, const Controls& c)
    : now (reading), reach (c.reach, SoftControl::slow), wander (c.wander), radius (c.radius), glow (c.glow), diffuse (c.diffuse),
      bloom (c.bloom, SoftControl::slow), tint (c.tint), flow (c.flow, SoftControl::slow), swell (c.swell), waves (c.waves, SoftControl::slow), expose (c.expose)
{
}

juce::Rectangle<float> AlgorithmPicture::areaOf (Algorithm a)
{
    if (a == Algorithm::orbit)
        return { 14.0f, 48.0f, 204.0f, 144.0f };   // beside the boxes
    return { 14.0f, 54.0f, a == Algorithm::drift ? 204.0f : 380.0f, 130.0f };
}

void AlgorithmPicture::advance (Algorithm chosen, bool synced)
{
    isSynced = synced;
    if (algorithm != chosen)
    {
        visible = algorithm == Algorithm::off ? 0.0f : visible - now.seconds / 0.1f;
        if (visible <= 0.0f)
        {
            visible = 0.0f;
            algorithm = chosen;
        }
    }
    else
    {
        visible = juce::jmin (1.0f, visible + now.seconds / 0.14f);
    }
    for (auto* control : { &reach, &wander, &radius, &glow, &diffuse, &bloom, &tint, &flow, &swell, &waves, &expose })
        control->advance (now.seconds);
    reachSeconds.advance (now.algorithm.reachSeconds, now.seconds, SoftControl::slow);
    flowSeconds.advance (now.algorithm.flowSeconds, now.seconds, SoftControl::slow);
    turnSatellites();
    followImages();
}

void AlgorithmPicture::draw (juce::Graphics& g)
{
    if (algorithm == Algorithm::off || visible <= 0.0f)
        return;
    const auto area = areaOf (algorithm);
    const float width = area.getWidth(), height = area.getHeight();
    light.open (g, width, height);
    switch (algorithm)
    {
        case Algorithm::drift: drawRibbons (width, height); break;
        case Algorithm::orbit: drawComets (width, height); break;
        case Algorithm::halo: drawVeils (width, height); break;
        case Algorithm::tide: drawSea (width, height); break;
        case Algorithm::afterimage: drawPrints (width, height); break;
        case Algorithm::off: break;
    }
    light.draw (g, area, visible);
}

// Four ribbons, one for each current. Along them is time, with now on the right. The line at the top is POSITION, and
// lower is further back. A ribbon is wide where its current rests and narrow where it moves fast.
void AlgorithmPicture::drawRibbons (float width, float height)
{
    for (int k = 0; k < 3; ++k)
        light.addThread (40, Light::usualWidths, [&] (int i)
        {
            const float e = number (i) / 40.0f;
            return Light::point ({ 4.0f + (width - 10.0f) * e, 10.0f + number (k - 1) * 1.6f + 1.2f * std::sin (8.0f * e + 2.0f * number (k) - 0.55f * now.time) },
                                 0.5f, 0.35f, 0.42f * std::sin (pi * juce::jmin (1.0f, 0.92f * e + 0.04f)));
        });

    constexpr int pieces = 44, threads = 8;
    constexpr double cyclesShown = 1.15;
    const float depth = (height - 30.0f) * reach.now(), open = 0.35f + 0.65f * reach.now();
    const float later = 0.5f * juce::jmin (4.0f, reachSeconds.now()) / HeardBands::secondsPerValue;
    for (int current = drift::numCurrents - 1; current >= 0; --current)
    {
        constexpr std::array<float, drift::numCurrents> tints { 0.98f, 0.7f, 0.38f, 0.04f };
        const float tinted = tints[static_cast<std::size_t> (current)];
        struct Step { float place, spread, twist; };
        std::array<Step, pieces + 1> steps;
        for (int i = 0; i <= pieces; ++i)
        {
            const double cycle = now.algorithm.driftCycles - (1.0 - static_cast<double> (i) / pieces) * cyclesShown;
            const auto at = drift::currentAt (current, cycle, wander.now(), isSynced);
            const float speed = juce::jmin (1.0f, std::abs (static_cast<float> (at.slope)) / 5.0f);
            steps[static_cast<std::size_t> (i)] = { static_cast<float> (at.place), 3.0f + 11.0f * std::sqrt (1.0f - speed * speed) * open,
                                                    std::cos (static_cast<float> (std::fmod (cycle, 2.0)) * pi + number (current) + 0.2f * now.time) };
        }
        for (int k = 0; k < threads; ++k)
        {
            const float off = (number (k) - 3.5f) / 3.5f;
            light.addThread (pieces, Light::usualWidths, [&] (int i)
            {
                const float e = number (i) / pieces, back = 1.0f - e;
                const auto& step = steps[static_cast<std::size_t> (i)];
                const float y = 12.0f + step.place * depth + off * step.spread * step.twist * (1.0f - 0.75f * std::pow (e, 5.0f))
                                + (1.2f + 1.6f * back) * std::sin (7.0f * e - 0.8f * now.time + 0.7f * number (k) + number (current));
                const float level = juce::jmin (1.0f, 1.1f * (1.0f - 0.3f * back) * now.bands.softly ((4 * k + current + 2) % numBands, 2.0f + 46.0f * back + step.place * later, 7.0f));
                return Light::point ({ 8.0f + (width - 26.0f) * e, y }, tinted + 0.08f * off, level, 0.44f * std::pow (e, 0.9f) * juce::jmin (1.0f, 14.0f * back + 0.25f));
            });
        }
        // Where it reads now.
        const float place = steps.back().place;
        float loud = 0.0f;
        for (int k = 0; k < 6; ++k)
            loud = juce::jmax (loud, now.bands.at ((5 * k + 2 * current + 3) % numBands, 2.0f + place * later));
        const Place end { width - 18.0f, 12.0f + place * depth };
        light.addLamp (end, 9.0f + 7.0f * loud, Light::colourOf (tinted, 0.15f), 0.22f + 0.4f * loud);
        light.addLamp (end, 2.6f + 1.4f * loud, Light::colourOf (tinted, 0.8f), 0.4f + 0.35f * loud);
    }
}

// Follows the engine's own turn. When RESONANCE changes or the song jumps, a comet takes the shortest way to its new place.
void AlgorithmPicture::turnSatellites()
{
    const float cycle = now.algorithm.orbitCycle;
    const auto resonance = static_cast<Resonance> (juce::roundToInt (now.algorithm.resonance));
    const float moved = std::abs (cycle - lastCycle);
    const bool jumps = resonance != lastResonance || juce::jmin (moved, 1.0f - moved) > 0.2f;
    lastCycle = cycle;
    lastResonance = resonance;
    for (std::size_t i = 0; i < angles.size(); ++i)
    {
        const float angle = twoPi * (cycle * static_cast<float> (orbit::turnsInCycle (resonance, static_cast<int> (i))) + number (static_cast<int> (i)) / orbit::numSatellites);
        if (jumps)
            behind[i] = std::remainder (angles[i] + behind[i] - angle, twoPi);
        behind[i] *= std::exp (-now.seconds / 0.25f);
        angles[i] = angle;
    }
}

// Three comets around the sound that is playing. The tail of each is what it has just played, and a comet in front is
// larger and brighter than one behind.
void AlgorithmPicture::drawComets (float width, float height)
{
    const float size = 0.28f + 0.6f * radius.now();
    const Place centre { 0.5f * width, 0.5f * height };
    const auto comet = [&] (int satellite)
    {
        const auto index = static_cast<std::size_t> (satellite);
        constexpr std::array<float, orbit::numSatellites> sizes { 0.66f, 0.83f, 1.0f }, tilts { -0.2f, 0.16f, -0.05f }, tints { 0.96f, 0.5f, 0.06f }, lengths { 0.62f, 0.56f, 0.5f };
        const float tinted = tints[index], length = twoPi * lengths[index], start = angles[index] + behind[index], tilt = tilts[index];
        const auto placeAt = [&] (float angle, float further) -> Place
        {
            const float z = size * sizes[index] * further, x = (0.5f * width - 6.0f) * z * std::sin (angle), y = (0.5f * height - 12.0f) * z * std::cos (angle);
            return { centre.x + x * std::cos (tilt) - y * std::sin (tilt), centre.y + 0.55f * x * std::sin (tilt) + y * std::cos (tilt) };
        };
        const auto& sound = now.satellites[index];

        light.addThread (72, { 0.8f, 0.0f, 0.0f }, [&] (int i)
        {
            const float angle = twoPi * number (i) / 72.0f;
            return Light::Point { placeAt (angle, 1.0f), Light::colourOf (tinted, 0.0f), { 0.07f + 0.09f * (0.5f + 0.5f * std::cos (angle)), 0.0f, 0.0f } };
        });
        for (int k = 0; k < 7; ++k)
        {
            constexpr int pieces = 54;
            const float off = (number (k) - 3.0f) / 3.0f;
            const int band = (4 * k + satellite + 2) % numBands;
            light.addThread (pieces, { 0.9f, 2.4f, 5.5f }, [&] (int i)
            {
                const float e = number (i) / pieces, angle = start - e * length, front = 0.5f + 0.5f * std::cos (angle);
                const float level = juce::jmin (1.0f, (0.22f + 1.1f * sound.at (band, 3.0f + 78.0f * e)) * (1.0f - 0.4f * e) * (0.12f + 0.88f * now.presence) + 0.06f);
                const float square = level * level, ends = 0.5f * std::pow (1.0f - e, 1.05f) * (0.45f + 0.55f * front);
                const float further = 1.0f + eased (e / 0.8f) * (0.19f * off + 0.06f * std::sin (6.0f * e + 1.7f * number (k) - 0.8f * now.time)) + 0.012f * off;
                return Light::Point { placeAt (angle, further), Light::colourOf (juce::jlimit (0.0f, 1.0f, tinted + 0.07f * off), 0.42f * level),
                                      { ends * (0.16f + 0.84f * level), ends * juce::jmin (1.0f, 1.1f * square), ends * 0.22f * square }, 0.75f + 0.35f * front };
            });
        }
        float loud = 0.0f;
        for (int band = satellite; band < numBands; band += 3)
            loud = juce::jmax (loud, sound.at (band, 3.0f));
        loud = juce::jmin (1.0f, 1.25f * loud);
        const float front = 0.5f + 0.5f * std::cos (start), scale = 0.55f + 0.45f * front;
        const auto head = placeAt (start, 1.0f);
        light.addLamp (head, (13.0f + 9.0f * loud) * scale, Light::colourOf (tinted, 0.1f), (0.42f + 0.4f * loud) * (0.45f + 0.55f * front));
        light.addLamp (head, (4.2f + 2.2f * loud) * scale, Light::colourOf (tinted, 0.85f), (0.6f + 0.25f * loud) * (0.5f + 0.5f * front));
    };
    for (int i = 0; i < orbit::numSatellites; ++i)
        comet (i);
    light.addLamp (centre, 15.0f + 12.0f * now.overall, violet, 0.2f + 0.3f * now.overall);
    light.addLamp (centre, 4.0f + 3.0f * now.overall, white, 0.4f + 0.5f * now.overall);
}

// A note and its overtones, the lows on the left. A needle is what the grains play, and the veil around it is the halo,
// where the light stays for as long as BLOOM says.
void AlgorithmPicture::drawVeils (float width, float height)
{
    const float angle = 0.5f * pi * glow.now(), veil = std::sin (angle), needle = std::cos (angle);
    const float spread = diffuse.now(), stays = bloom.now(), tilt = 2.0f * tint.now() - 1.0f, bottom = height - 7.0f;
    constexpr int partials = 5, pieces = 34, longest = 180;
    for (int partial = 0; partial < partials; ++partial)
    {
        const float along = number (partial) / (partials - 1), x = width * (0.12f + 0.76f * along);
        const int band = 2 + 6 * partial;
        const float line = (height - 16.0f) * (0.96f - 0.44f * along);
        const float tall = juce::jlimit (8.0f, height - 12.0f, line * (1.0f + 0.7f * tilt * (2.0f * along - 1.0f)));
        const float side = width * (0.03f + 0.11f * spread);
        std::array<float, longest + 2> levels;   // by age
        for (int i = 0; i < static_cast<int> (levels.size()); ++i)
            levels[static_cast<std::size_t> (i)] = juce::jmin (1.0f, 1.05f * juce::jmax (now.bands.at (band, number (i) + 1.5f), now.bands.at (band + 2, number (i) + 1.5f), now.bands.at (band - 2, number (i) + 1.5f)));
        const auto levelAt = [&] (float ago)
        {
            const float at = juce::jlimit (0.0f, number (longest), ago);
            const auto first = static_cast<std::size_t> (at);
            return levels[first] + (at - number (static_cast<int> (first))) * (levels[first + 1] - levels[first]);
        };
        const auto lingering = [&] (float ago)
        {
            float most = 0.0f;
            for (int i = 0; i < 6; ++i)
                most = juce::jmax (most, levelAt (ago + number (i) * (3.0f + 14.0f * stays)) * (1.0f - number (i) / 6.5f));
            return most;
        };

        for (int k = 0; k < 11; ++k)
        {
            const float o = number (k + 1) / 11.0f, high = tall * (1.0f - 0.72f * std::pow (o, 1.4f)) * (0.94f + 0.06f * std::sin (0.55f * now.time + 1.3f * number (k) + number (partial)));
            const float wide = side * (0.35f + 0.95f * o);
            light.addThread (pieces, { 1.0f + 0.5f * spread, 2.6f + 1.6f * spread, 6.5f + 4.0f * spread }, [&] (int i)
            {
                const float e = 2.0f * number (i) / pieces - 1.0f, bell = std::exp (-3.4f * e * e);
                const Place at { x + 1.35f * wide * e + 1.6f * std::sin (4.0f * e + 0.8f * now.time + number (k + 2 * partial)), bottom - high * (bell - 0.033f) / 0.967f };
                const float level = juce::jmin (1.0f, 0.08f + lingering (2.0f + bell * (8.0f + 34.0f * stays) + 2.0f * number (k)));
                return Light::point (at, along, level, 0.42f * veil * (0.9f - 0.5f * o) * (0.35f + 0.65f * bell) * juce::jmin (1.0f, 4.0f * (1.0f - std::abs (e))));
            });
        }
        const float level = levelAt (2.0f);
        light.addThread (20, { 1.5f, 3.0f, 7.0f }, [&] (int i)
        {
            const float e = number (i) / 20.0f;
            return Light::point ({ x, bottom - line * e }, along, 0.4f + 0.4f * level, (0.35f + 0.55f * level) * needle * (1.0f - std::pow (e, 5.0f)));
        });
        light.addLamp ({ x, bottom - line }, 8.0f, Light::colourOf (along, 0.4f), 0.6f * needle * level);
    }
}

// The sound from its lows at the bottom to its highs at the top. A region that the wave holds back lies further to the
// right, and one that it raises is brighter and thicker.
void AlgorithmPicture::drawSea (float width, float height)
{
    constexpr int threads = 34, pieces = 36;
    const float length = 0.42f * width, later = flowSeconds.now() / HeardBands::secondsPerValue;
    for (int thread = 0; thread < threads; ++thread)
    {
        const float up = number (thread) / (threads - 1);
        const float crest = 0.5f - 0.5f * std::cos (twoPi * (waves.value() * up - now.algorithm.tideCycle));
        const float x = 8.0f + (width - length - 20.0f) * flow.now() * crest, y = height - 7.0f - (height - 16.0f) * up;
        const float rise = swell.now() * (2.0f * crest - 1.0f);
        const int band = juce::roundToInt (up * (numBands - 1));
        light.addThread (pieces, { 1.1f + 0.6f * rise, 2.4f + rise, 5.5f + 2.0f * rise }, [&] (int i)
        {
            const float e = number (i) / pieces;
            const Place at { x + length * e, y - 6.0f * swell.now() * crest * std::sin (pi * e) + 1.3f * std::sin (7.0f * e - 0.8f * now.time + 9.0f * up) + 0.8f * std::sin (13.0f * e + 0.55f * now.time + 5.0f * up) };
            const float level = juce::jlimit (0.0f, 1.0f, (0.2f * now.presence + 1.2f * now.bands.softly (band, 2.0f + later * crest + 30.0f * (1.0f - e), 6.0f)) * (1.0f + 0.85f * rise));
            return Light::point (at, up, level, 0.62f * (0.55f + 0.4f * rise) * juce::jmin (1.0f, 7.0f * e) * juce::jmin (1.0f, 5.0f * (1.0f - e)));
        });
    }
}

void AlgorithmPicture::followImages()
{
    for (auto& print : prints)
        print.isThere = false;
    bool any = false;
    for (std::size_t i = 0; i < now.images.size(); ++i)
    {
        const auto& image = now.images[i];
        if (image.level <= 0.0f)
            continue;
        any = true;
        auto print = std::find_if (prints.begin(), prints.end(), [&] (const Print& p) { return juce::exactlyEqual (p.image.number, image.number); });
        if (print == prints.end())
        {
            // One that was there before the window opened does not flash.
            prints.push_back ({ .image = image, .age = image.level > 0.9f ? 0.0f : 10.0f });
            print = prints.end() - 1;
        }
        print->image = image;
        print->isThere = true;
        // The shape of its sound, 45 dB from its loudest band to nothing.
        const auto& levels = now.forms[i];
        const float loudest = *std::max_element (levels.begin(), levels.end());
        fx::Bands form;
        for (int band = 0; band < numBands; ++band)
        {
            float sum = 0.0f, weights = 0.0f;
            for (int k = juce::jmax (0, band - 3); k <= juce::jmin (numBands - 1, band + 3); ++k)
            {
                const float weight = number (4 - std::abs (k - band));
                sum += weight * (loudest > -90.0f ? HeardBands::brightnessOf (levels[static_cast<std::size_t> (k)] - loudest - 15.0f) : 0.0f);
                weights += weight;
            }
            form[static_cast<std::size_t> (band)] = sum / weights;
        }
        const float most = juce::jmax (0.15f, *std::max_element (form.begin(), form.end()));
        for (std::size_t band = 0; band < form.size(); ++band)
            print->form[band] += (1.0f - std::exp (-now.seconds / 0.04f)) * (form[band] / most - print->form[band]);
    }
    for (auto& print : prints)
    {
        print.age += now.seconds;
        print.visible = juce::jlimit (0.0f, 1.0f, print.visible + (print.isThere ? 1.0f : -1.0f) * now.seconds / (print.isThere ? 0.1f : 0.25f));
    }
    std::erase_if (prints, [] (const Print& p) { return ! p.isThere && p.visible <= 0.0f; });
    examples = juce::jlimit (0.0f, 1.0f, examples + (any || now.presence > 0.05f ? -now.seconds / 0.25f : now.seconds));
}

void AlgorithmPicture::drawPrints (float width, float height)
{
    if (examples > 0.0f)
        for (int i = afterimage::mostImages - 1; i >= 0; --i)
        {
            const float age = number (i) / afterimage::mostImages, turns = 0.618034f * number (i) + 0.55f;
            Print print { .image = { 1.7f * (turns - std::floor (turns)) - 0.85f, 0.6f * std::exp (-3.0f * age), 0.6f * age, 0.0f }, .age = 10.0f, .visible = examples };
            for (int band = 0; band < numBands; ++band)
                print.form[static_cast<std::size_t> (band)] = 0.35f + 0.3f * std::sin (0.42f * number (band) + 1.9f * number (i));
            drawPrint (print, width, height);
        }
    for (const auto& print : prints)
        drawPrint (print, width, height);
}

// The shape of the sound at one moment, mirrored, with the lows at the bottom. It keeps its place while it steps back,
// fades and comes undone.
void AlgorithmPicture::drawPrint (const Print& print, float width, float height)
{
    constexpr int pieces = 34;
    const float level = print.image.level * print.visible;
    if (level < 0.03f)
        return;
    const float aged = juce::jmin (1.0f, -std::log (juce::jmax (1.0e-3f, print.image.level)) / 2.6f), pan = print.image.pan;
    const float deep = 1.0f - 0.62f * (1.0f - std::exp (-2.0f * aged)), undone = print.image.blur, flash = std::exp (-3.2f * print.age);
    const float half = (0.5f * height - 7.0f) * deep, strength = std::sqrt (expose.now());
    const Place centre { 0.5f * width + pan * (0.5f * width - 46.0f) * (0.72f + 0.28f * deep), 0.5f * height - 14.0f * (1.0f - deep) };
    for (int k = 0; k < 5; ++k)
        for (const float side : { -1.0f, 1.0f })
            light.addThread (pieces, { 0.9f + undone, 2.4f + 2.0f * undone, 6.0f + 4.0f * undone }, [&] (int i)
            {
                const float e = number (i) / pieces, band = e * (numBands - 1);
                const auto first = static_cast<std::size_t> (juce::jmin (numBands - 2, static_cast<int> (band)));
                const float form = print.form[first] + (band - number (static_cast<int> (first))) * (print.form[first + 1] - print.form[first]);
                const float wide = (2.0f + 30.0f * form) * std::pow (juce::jmax (0.0f, std::sin (pi * e)), 0.6f) * (1.0f - 0.21f * number (k)) * deep * (1.0f + 1.1f * undone);
                const Place at { centre.x + side * wide + undone * (7.0f + 5.0f * number (k)) * std::sin (6.0f * e + 0.8f * now.time + 2.1f * number (k) + 9.0f * pan),
                                 centre.y + half * (1.0f - 2.0f * e) * (1.0f + 0.05f * undone * std::sin (3.0f * number (k) + 0.55f * now.time)) };
                const float shine = juce::jmin (1.0f, level * (0.3f + 0.75f * form) * (1.0f - 0.45f * undone) + 0.3f * flash * print.visible);
                const float ends = std::sqrt (std::sin (pi * juce::jmin (1.0f, 0.04f + 0.96f * e)));
                return Light::point (at, e * (1.0f - 0.45f * undone), shine,
                                     0.6f * strength * juce::jmin (1.0f, 1.5f * print.visible) * (0.2f + 0.8f * level) * (1.0f - 0.5f * undone) * (1.0f - 0.13f * number (k)) * (std::isfinite (ends) ? ends : 0.0f));
            });
}

} // namespace nebula::ui
