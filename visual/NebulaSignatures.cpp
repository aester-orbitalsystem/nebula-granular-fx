// What the algorithm in use does, drawn where it does it. Each sign follows the real engine: where the satellites are,
// where the wave is, how long the halo takes to die away. Without an algorithm the nebula is untouched.
#include "NebulaRenderer.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace nebula::visual
{

namespace
{
constexpr float signDose = 1.0f;   // how much of it shows, 0 to 1, chosen by eye in the prototype
constexpr float fullTurn = 6.28318f;
using Algorithm = Signature::Algorithm;

float unit (float x) { return std::clamp (x, 0.0f, 1.0f); }
float share (float seconds, float duration) { return 1.0f - std::exp (-seconds / duration); }

void set (std::array<float, 48>& all, int index, std::array<float, 4> four)
{
    std::copy (four.begin(), four.end(), all.begin() + index * 4);
}
}

void NebulaRenderer::showSignature (const Hearing& sound, const Controls& controls, float seconds)
{
    const auto active = (size_t) signature.algorithm;
    const bool wasOn = signs.on[active] > 0.0f;
    for (size_t i = 1; i < signs.on.size(); ++i)
    {
        auto& on = signs.on[i];
        on += ((i == active ? 1.0f : 0.0f) - on) * share (seconds, 0.25f);
        if (on < 0.002f)
            on = 0.0f;
    }
    if (active != 0)
    {
        const auto before = std::exchange (signs.last[active], signature);
        // An LFO may throw these about from one picture to the next, and the whole nebula would flicker.
        const auto ease = [&] (float& now, float old) { now = wasOn ? old + (now - old) * share (seconds, 0.12f) : now; };
        auto& now = signs.last[active];
        ease (now.orbit.radius, before.orbit.radius);
        ease (now.halo.glow, before.halo.glow);
        ease (now.halo.diffuse, before.halo.diffuse);
        ease (now.halo.tint, before.halo.tint);
        ease (now.afterimage.expose, before.afterimage.expose);
    }

    signs.haloGain = signs.tint = signs.dim = 0.0f;
    signs.core = signs.waves = signs.glow = 1.0f;
    signs.showsImages = false;
    signs.numLamps = 0;
    signs.dose = signDose * (1.0f - rest.amount);
    const float loud = std::min (1.0f, sound.level * 1.6f), wet = std::min (1.0f, controls.mix * 1.6f) * signs.dose;
    const auto shown = [this] (Algorithm a) -> const Signature* { return signs.on[(size_t) a] > 0.0f ? &signs.last[(size_t) a] : nullptr; };
    const auto *satellites = shown (Algorithm::orbit), *currents = shown (Algorithm::drift), *sea = shown (Algorithm::tide);

    if (satellites != nullptr)
        showOrbit (satellites->orbit, wet, seconds);
    else
        signs.cycle.reset();
    if (currents != nullptr)
        showDrift (currents->drift, wet, loud, seconds);
    else
        signs.currents.reset();
    if (sea != nullptr)
        showTide (sea->tide, sound, wet, loud, seconds);
    if (const auto* now = shown (Algorithm::halo))
        showHalo (now->halo, wet, loud, seconds);
    if (const auto* now = shown (Algorithm::afterimage))
        showImages (now->afterimage, wet, seconds);
    else
        signs.tiles = {};

    // When an algorithm is switched off, what is left of it fades.
    if (satellites != nullptr || currents != nullptr || sea != nullptr)
        signs.trace = 1.0f;
    else if (signs.trace > 0.01f)
    {
        std::array<float, 48> nowhere {};
        for (int i = 0; i < 12; ++i)
            set (nowhere, i, { 0.0f, 0.0f, 1.0f, 0.0f });
        const float left = std::exp (-seconds / 0.16f);
        drawLamps (nowhere, {}, 1.0f, left, 0.0f);
        signs.trace *= left;
    }
}

// Twelve soft lights. spots: x, y, size, strength. effects: how far behind the gas, how much it gathers, how much colder.
void NebulaRenderer::drawLamps (const std::array<float, 48>& spots, const std::array<float, 48>& effects, float across, float lasting, float on)
{
    begin (lights, { { "F", marks.texture[0] } });
    gl.Uniform4fv (uniform ("S"), 12, spots.data());
    gl.Uniform4fv (uniform ("W"), 12, effects.data());
    gl.Uniform2f (uniform ("wide"), across, 1.0f);
    gl.Uniform1f (uniform ("soft"), lasting);
    gl.Uniform1f (uniform ("on"), on);
    end (marks);
}

// Three lights ride the ellipse of the ORBITAL SYSTEM mark, in front of the gas and behind it, each as loud as the
// sound its satellite reads. Between two pictures they are drawn along their way.
void NebulaRenderer::showOrbit (const Signature::Orbit& now, float wet, float seconds)
{
    constexpr std::array<std::array<float, 3>, 3> turnsOf { { { 2.0f, 2.0f, 2.0f }, { 8.0f, 4.0f, 2.0f }, { 4.0f, 3.0f, 2.0f } } };
    constexpr std::array sizes { 0.7f, 0.85f, 1.0f };
    constexpr float tilt = 0.16f;
    const auto& turns = turnsOf[(size_t) std::clamp (now.resonance, 0, 2)];
    const float before = signs.cycle.value_or (now.cycle), gone = now.cycle - before, advanced = gone - std::floor (gone);
    const bool jumped = advanced >= 0.2f;   // another place in the song
    const float from = jumped ? now.cycle : now.cycle - advanced;
    signs.cycle = now.cycle;
    signs.turnRate += ((jumped ? 0.0f : advanced * turns[1] / seconds) - signs.turnRate) * share (seconds, 0.4f);
    signs.loudest = std::max ({ 0.03f, signs.loudest * std::exp (-seconds / 6.0f), now.heard[0], now.heard[1], now.heard[2] });

    const float reach = std::min (0.95f, aspect * 0.30f), c = std::cos (tilt), s = std::sin (tilt);
    std::array<float, 48> spots {}, effects {};
    for (size_t i = 0; i < 3; ++i)
    {
        auto& loud = signs.satellites[i];
        const float heardNow = std::sqrt (unit (now.heard[i] / signs.loudest));
        loud += (heardNow - loud) * share (seconds, heardNow > loud ? 0.03f : 0.22f);
        for (int j = 0; j < 4; ++j)
        {
            const float angle = fullTurn * ((from + (now.cycle - from) * (float) (j + 1) / 4.0f) * turns[i] + (float) i / 3.0f), size = now.radius * sizes[i];
            const float x = size * std::sin (angle), y = size * std::cos (angle) * -0.27f, away = 0.5f * (1.0f - std::cos (angle)), far = away * size;
            const std::array place { eyeX * 0.55f + (x * c - y * s) * reach, eyeY * 0.5f + x * s + y * c };
            const int at = (int) i * 4 + j;
            set (spots, at, { place[0], place[1], 0.115f - 0.035f * far, loud * wet * (5.6f - 2.8f * far) / 4.0f * std::min (1.0f, 0.35f + now.radius * 2.0f) });
            set (effects, at, { away * std::min (1.0f, size * 1.6f), loud * wet * 0.05f, 0.0f, 0.0f });
            signs.lamps[i] = place;
        }
    }
    signs.numLamps = 3;
    const float on = signs.on[(size_t) Algorithm::orbit];
    signs.dim = 0.55f * on * signs.dose * std::min (1.0f, now.radius * 2.5f);   // the satellites carry the light of the heart
    const float lasting = std::max (0.12f, std::min (0.7f, 0.11f / std::max (1.0e-6f, signs.turnRate)));
    drawLamps (spots, effects, 0.8f, std::exp (-seconds * motion / lasting), on);
}

// Four long lights, each at its own height, at the very moment its grains read: old on the left, now on the right.
// One that moves into the past turns colder.
void NebulaRenderer::showDrift (const Signature::Drift& now, float wet, float loud, float seconds)
{
    constexpr std::array heights { -0.23f, 0.08f, -0.08f, 0.23f }, behind { 0.2f, 0.8f, 0.35f, 0.65f };
    std::array<float, 48> spots {}, effects {};
    for (int i = 0; i < 12; ++i)
        set (spots, i, { 0.0f, 0.0f, 1.0f, 0.0f });
    const float strength = std::sqrt (loud);
    std::array<float, 4> across {};
    for (size_t i = 0; i < 4; ++i)
    {
        const float past = std::cbrt (unit (now.currents[i].delaySeconds / 4.0f)), to = (0.45f - 0.90f * past) * aspect * 0.82f;
        const float x = signs.currents ? (*signs.currents)[i] + (to - (*signs.currents)[i]) * share (seconds, 0.12f) : to;
        const float y = eyeY * 0.5f + heights[i] + 0.05f * std::sin (x * 2.1f + (float) i * 2.0f + turn * 0.05f);
        across[i] = x;
        signs.lamps[i] = { x, y };
        set (spots, (int) i, { x, y, 0.075f, strength * wet * 2.2f });
        set (effects, (int) i, { behind[i], strength * wet * 0.07f, strength * wet * 0.55f * unit (now.currents[i].speed * 1.5f), 0.0f });
    }
    signs.currents = across;
    signs.numLamps = 4;
    const float on = signs.on[(size_t) Algorithm::drift];
    signs.dim = std::max (signs.dim, 0.55f * on * signs.dose);
    drawLamps (spots, effects, 0.24f, std::exp (-seconds * motion / 0.3f), on);
}

void NebulaRenderer::showTide (const Signature::Tide& now, const Hearing& sound, float wet, float loud, float seconds)
{
    auto& regions = signs.regions;
    for (size_t i = 0; i < regions.size(); ++i)
    {
        const float energy = std::max ({ 0.0f, sound.energy[i * 3], sound.energy[i * 3 + 1], sound.energy[i * 3 + 2] });
        regions[i] += (std::min (1.0f, 0.25f * loud + 1.1f * std::sqrt (energy)) - regions[i]) * share (seconds, 0.3f);
    }
    std::array<float, 16> even {};
    for (size_t i = 0; i < even.size(); ++i)
        even[i] = (regions[i > 0 ? i - 1 : 0] + 2.0f * regions[i] + regions[std::min<size_t> (15, i + 1)]) / 4.0f;

    begin (tide, { { "F", marks.texture[0] }, { "N", noise, true } });
    gl.Uniform1fv (uniform ("b"), 16, even.data());
    gl.Uniform4f (uniform ("K"), now.cycle, now.waves, std::pow (unit (now.swell), 0.75f) * wet, std::sqrt (unit (now.flowSeconds)) * wet);
    gl.Uniform1f (uniform ("soft"), std::exp (-seconds * motion / 0.10f));
    gl.Uniform1f (uniform ("on"), signs.on[(size_t) Algorithm::tide]);
    end (marks);
}

void NebulaRenderer::holdHalo (float up, float down, float on)
{
    begin (hold, { { "F", halo.texture[0] }, { "J", soft.texture[0] } });
    gl.Uniform1f (uniform ("up"), up);
    gl.Uniform1f (uniform ("down"), down);
    gl.Uniform1f (uniform ("on"), on);
    end (halo);
}

// DIFFUSE is the width of the halo. It opens in 6 % of BLOOM and falls with it, as in the engine.
void NebulaRenderer::showHalo (const Signature::Halo& now, float wet, float loud, float seconds)
{
    const float reach = 0.032f + 0.034f * std::pow (unit (now.diffuse), 0.7f), bloom = std::max (0.05f, now.bloomSeconds);
    begin (widen, { { "F", matter.texture[0] } });
    gl.Uniform2f (uniform ("d"), reach * 1.5f / aspect, 0.0f);
    gl.Uniform1f (uniform ("body"), 1.0f);
    end (soft);
    begin (widen, { { "F", soft.texture[0] } });
    gl.Uniform2f (uniform ("d"), 0.0f, reach * 0.8f);
    gl.Uniform1f (uniform ("body"), 0.0f);
    end (soft);
    holdHalo (share (seconds * motion, std::max (0.08f, 0.06f * bloom + 0.1f)), share (seconds * motion, bloom * 0.29f), loud);

    const float angle = 1.5708f * unit (now.glow), shown = wet * signs.on[(size_t) Algorithm::halo];
    signs.haloGain = std::sin (angle) * shown * 1.55f;
    signs.core = 1.0f - shown * 0.72f * (1.0f - std::cos (angle));
    signs.tint = now.tint;
    signs.waves = 1.0f - 0.6f * now.glow * shown;
    signs.glow = 1.0f - 0.8f * now.glow * shown;
}

// Each image keeps the outline of the matter from the moment the engine took it. The images step back while there is
// playing, then fade and dissolve as they do in the sound.
void NebulaRenderer::showImages (const Signature::Afterimage& now, float wet, float seconds)
{
    const auto isSame = [] (const std::optional<float>& kept, float pan) { return kept.has_value() && std::abs (*kept - pan) < 1.0e-4f; };
    auto& tiles = signs.tiles;
    for (auto& tile : tiles)
        if (std::none_of (now.images.begin(), now.images.end(), [&] (const auto& image) { return image.level > 0.0f && isSame (tile, image.pan); }))
            tile.reset();

    std::array<float, 32> shown {};
    for (const auto& image : now.images)
    {
        if (image.level <= 0.0f)
            continue;
        auto tile = std::find_if (tiles.begin(), tiles.end(), [&] (const auto& kept) { return isSame (kept, image.pan); });
        if (tile == tiles.end())
        {
            tile = std::find (tiles.begin(), tiles.end(), std::nullopt);
            if (tile == tiles.end())
                continue;
            *tile = image.pan;
            keepImage ((int) (tile - tiles.begin()));
        }
        const float age = std::min (1.0f, -std::log (image.level) / 3.45f);
        const std::array values { image.pan * 0.07f * aspect, std::pow (image.level, 1.1f) * (1.0f - 0.3f * image.blur), 0.010f + 0.09f * image.blur, 1.0f / (1.0f + 0.34f * age) };
        std::copy (values.begin(), values.end(), shown.begin() + (tile - tiles.begin()) * 4);
    }
    signs.playing += (unit (now.heard * 5.0f) - signs.playing) * share (seconds, 0.2f);

    begin (images, { { "F", imprints.texture[0] } });
    gl.Uniform4fv (uniform ("G"), 8, shown.data());
    gl.Uniform2f (uniform ("C"), eyeX, eyeY);
    end (soft);
    const float on = signs.on[(size_t) Algorithm::afterimage], change = share (seconds * motion, 0.25f);
    holdHalo (change, change, on);
    signs.haloGain = std::min (1.0f, now.expose * 1.3f) * wet * (1.0f - 0.4f * signs.playing) * on;
    signs.core = 1.0f;
    signs.tint = 0.0f;
    signs.showsImages = true;
    signs.dim = std::max (signs.dim, 0.15f * on * now.expose * signs.dose);
}

// Draws the matter as it is into one of the eight tiles.
void NebulaRenderer::keepImage (int tile)
{
    const int width = imprints.width / 4, height = imprints.height / 2;
    begin (widen, { { "F", matter.texture[0] } });
    gl.Uniform2f (uniform ("d"), 0.0f, 0.0f);
    gl.Uniform1f (uniform ("body"), 1.0f);
    gl.BindFramebuffer (NEBULA_GL_FRAMEBUFFER, imprints.framebuffer[0]);
    gl.Viewport (tile % 4 * width, tile / 4 * height, width, height);
    gl.DrawArrays (NEBULA_GL_TRIANGLES, 0, 3);
}

// ORBIT and DRIFT: half of the last drops are left where a light passes, so it always has gas to cross.
void NebulaRenderer::leaveAtLamp()
{
    if (signs.numLamps == 0 || drops == 0)
        return;
    const float on = std::max (signs.on[(size_t) Algorithm::drift], signs.on[(size_t) Algorithm::orbit]);
    if (random() > 0.55f * signs.dose * on)
        return;
    const auto& lamp = signs.lamps[(size_t) (random() * (float) signs.numLamps)];
    const float stretched = signs.on[(size_t) Algorithm::drift] > 0.5f ? 2.0f : 1.0f;
    const auto moved = bend (lamp[0], lamp[1]);
    const auto at = (size_t) (drops - 1) * 4;
    places[at] = lamp[0] + moved[0] + bell() * 0.16f * stretched;
    places[at + 1] = lamp[1] + moved[1] + bell() * 0.10f / stretched;
}

} // namespace nebula::visual
