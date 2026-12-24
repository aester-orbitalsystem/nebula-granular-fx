// The hidden moments: the supernova, the black hole that it sometimes leaves, and the shooting star.
// They only change the picture. When none of them runs, the nebula is the usual one.
#include "NebulaRenderer.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace nebula::visual
{

namespace
{
constexpr float dark = 0.9f;        // seconds of black before the blast
constexpr float holeLives = 21.0f;  // seconds
constexpr float ringLives = 75.0f, ringEvery = 180.0f, cometCrosses = 95.0f, cometEvery = 260.0f;   // seconds
constexpr float shaking = 0.007f;   // of the view's height, at the blast

float unit (float x) { return std::clamp (x, 0.0f, 1.0f); }
float smooth (float x) { x = unit (x); return x * x * (3.0f - 2.0f * x); }

// The controls step back over the last beats.
float heartLeaves (float charge) { return 1.0f - smooth ((charge - 0.5f) / 0.45f); }

// A burst of light, over in half a second.
float glint (float t) { return t < 0.0f ? 0.0f : smooth (t / 0.07f) * std::exp (-std::max (0.0f, t - 0.07f) / 0.20f); }
}

// As for real stars, mass decides: the denser the nebula, the likelier a black hole.
// 1 in 100 at the bottom of DENSITY, 1 in 10 in the middle, 95 % at the top.
float NebulaRenderer::holeChance (float density)
{
    return 0.95f * std::pow (unit (std::log2 (std::max (0.5f, density) * 2.0f) / 7.0f), 4.0f);
}

// The sleeping gas gives way to the mouse like smoke. Held down and still, a heart starts to beat there. It bursts on its last beat;
// let go or moved before that, it calms down and the nebula sleeps again. Sound ends all of it at once.
void NebulaRenderer::followHand (const Hearing& sound, float seconds)
{
    constexpr int lastBeat = 12;
    constexpr float firstGap = 1.15f, shorter = 0.86f, wait = 0.55f;
    const auto& now = surprises.hand;
    const bool isAsleep = rest.amount > 0.9f && sound.level <= 0.04f && ! orbit && ! nova && ! surprises.hold;
    if (now.isOver && isAsleep)
    {
        if (! hand.isOver)
        {
            hand.x = hand.restX = now.x;
            hand.y = hand.restY = now.y;
            hand.speedX = hand.speedY = 0.0f;
        }
        const float share = 1.0f - std::exp (-seconds / 0.045f), x = hand.x + (now.x - hand.x) * share, y = hand.y + (now.y - hand.y) * share;
        hand.speedX = (x - hand.x) / seconds;
        hand.speedY = (y - hand.y) / seconds;
        hand.x = x;
        hand.y = y;
    }
    else
        hand.speedX = hand.speedY = 0.0f;
    hand.isOver = now.isOver && isAsleep;
    const float speed = std::hypot (hand.speedX, hand.speedY);
    hand.idle = speed > 0.02f ? 0.0f : hand.idle + seconds;
    const float glow = hand.isOver ? std::min (1.0f, speed / 0.9f) * (now.isDown ? 0.42f : 0.26f) : 0.0f;
    hand.glow += (glow - hand.glow) * (1.0f - std::exp (-seconds / (sound.level > 0.04f ? 0.06f : glow > hand.glow ? 0.12f : 0.45f)));
    if (hand.glow < 0.002f)
        hand.glow = 0.0f;

    if (! now.isDown)
        hand.isUsed = false;
    // A hand is never quite still, and less so while it holds a button for long.
    if (std::hypot (now.x - hand.restX, now.y - hand.restY) > (heart ? 0.050f : 0.012f) || ! now.isDown || ! hand.isOver)
    {
        hand.restX = now.x;
        hand.restY = now.y;
        hand.still = 0.0f;
    }
    else
        hand.still += seconds;

    if (! heart && hand.still >= wait && ! hand.isUsed)
    {
        heart = Heart {};
        heart->x = hand.restX;
        heart->y = hand.restY;
    }
    if (! heart)
        return;
    auto& h = *heart;
    if (hand.still <= 0.0f)
        h.isHeld = false;
    h.age += seconds;
    h.sinceBeat += seconds;
    h.on += ((h.isHeld ? 1.0f : 0.0f) - h.on) * (1.0f - std::exp (-seconds / (h.isHeld ? 0.10f : sound.level > 0.04f ? 0.06f : 0.45f)));
    if (h.isHeld && h.age >= h.next)
    {
        if (h.beats == lastBeat)
        {
            nova = Nova {};
            nova->x = h.x;
            nova->y = h.y;
            nova->isFromHeart = true;
            hand.isUsed = true;
            hand.glow = h.pulse;   // goes out while the gas falls in
            heart.reset();
            return;
        }
        const float part = (float) h.beats / (float) (lastBeat - 1);
        h.power = 0.60f + 0.40f * std::pow (part, 1.3f);
        h.gap = firstGap * std::pow (shorter, (float) h.beats);
        h.next += h.gap;
        h.sinceBeat = 0.0f;
        ++h.beats;
    }
    if (h.isHeld)
        h.charge += (std::max (0.0f, (float) (h.beats - 1) / (float) (lastBeat - 1)) - h.charge) * (1.0f - std::exp (-seconds / 0.25f));
    // Two strokes, as a heart has.
    const auto stroke = [] (float t) { return t < 0.0f ? 0.0f : smooth (t / 0.07f) * std::exp (-std::max (0.0f, t - 0.07f) / 0.13f); };
    const float strokes = h.power * std::max (stroke (h.sinceBeat), 0.62f * stroke (h.sinceBeat - std::min (0.24f, 0.36f * h.gap)));
    h.pulse = strokes + 0.55f * h.charge * h.charge;
    // Then it lets go of the gas again. The faster it beats, the less time there is for that, so the gas gathers.
    h.pull = strokes - h.power * 0.24f * h.sinceBeat / (0.2f * 0.2f) * std::exp (-h.sinceBeat / 0.2f);
    if (! h.isHeld && h.on < 0.01f)
        heart.reset();
}

// What the hand and the heart do to the gas.
void NebulaRenderer::stir (float seconds)
{
    const float speed = std::hypot (hand.speedX, hand.speedY);
    if (hand.isOver && speed > 0.02f)
    {
        const bool isDown = surprises.hand.isDown;
        const float fast = std::min (1.0f, speed / 1.2f), push = (isDown ? 0.80f : 0.50f) * std::tanh (speed / 0.6f) * (1.0f - std::exp (-seconds / 0.10f));
        const float amount = (isDown ? 0.45f : 0.22f) * fast * seconds * 4.0f;
        const auto moved = bend (hand.x, hand.y);   // so that the picture finds the gas under the mouse
        addDrop ({ hand.x + moved[0], hand.y + moved[1], 0.075f, 0.0f }, { amount * 0.5f, amount * 0.7f, amount * 0.25f, amount * 0.25f },
                 { hand.speedX / speed, hand.speedY / speed, 1.2f, push });
    }
    if (surprises.storm > 0.0f)
    {
        // Three winds that chase each other round the picture, and change their minds.
        stormTime += seconds;
        for (int i = 0; i < 3; ++i)
        {
            const float turn = stormTime * (2.3f + 0.7f * (float) i) + 2.1f * (float) i, wobble = 1.7f * std::sin (1.3f * stormTime + (float) i);
            const float x = 0.62f * std::cos (turn), y = 0.24f * std::sin (1.4f * turn + wobble), way = turn + 1.57f + wobble;
            const float amount = surprises.storm * seconds * 1.3f;
            const auto moved = bend (x, y);
            addDrop ({ x + moved[0], y + moved[1], 0.11f, 0.0f }, { amount * 0.6f, amount * 0.6f, amount * 0.5f, amount * 0.3f },
                     { std::cos (way), std::sin (way), 1.4f, 1.5f * surprises.storm * (1.0f - std::exp (-seconds / 0.08f)) });
        }
    }
    if (heart)
    {
        const float amount = heart->on * (0.35f + 0.65f * heart->charge) * seconds * 1.7f;
        const auto moved = bend (heart->x, heart->y);
        for (int i = 0; i < 3; ++i)
            addDrop ({ heart->x + moved[0] + bell() * 0.09f, heart->y + moved[1] + bell() * 0.07f, 0.045f + 0.045f * random(), 0.0f },
                     { amount * 0.45f, amount * 0.7f, amount * 0.2f, amount * 0.35f * heart->pulse }, { 1.0f, 0.0f, 1.0f, 0.0f });
    }
}

// While the logo is held the star turns faster and faster, and the gas falls into it. Let go before the end and everything comes back.
// At the end: dark for a moment, then the blast, then another form is born.
void NebulaRenderer::collapse (const Hearing& sound, const Controls& controls, float seconds)
{
    if (! nova && ! surprises.hold)
        return;
    heart.reset();
    if (! nova)
    {
        nova = Nova {};
        nova->x = eyeX * 0.5f;
        nova->y = eyeY * 0.25f;
    }
    auto& n = *nova;
    if (n.burst < 0.0f && n.isFromHeart)
    {
        n.on = 1.0f;
        n.held = unit (n.held + seconds / 0.75f);
        if (n.held >= 1.0f)
            n.burst = dark - 0.45f;
    }
    else if (n.burst < 0.0f)
    {
        n.held = unit (n.held + (surprises.hold ? seconds / 3.2f : -seconds / 0.9f));
        n.on += ((surprises.hold ? 1.0f : 0.0f) - n.on) * (1.0f - std::exp (-seconds / (surprises.hold ? 0.25f : 0.2f)));
        n.turn += seconds * (2.4f + 34.0f * std::pow (n.held, 2.6f));
        if (n.held <= 0.0f && ! surprises.hold && n.on < 0.02f)
            return endNova();
        if (n.held >= 1.0f)
            n.burst = 0.0f;
    }
    else
    {
        const float before = std::exchange (n.burst, n.burst + seconds);
        if (before < dark && n.burst >= dark)
        {
            if (! n.isFromHeart && random() < holeChance (controls.density))
                n.hole = Hole {};
            reform (controls);
        }
        if (n.burst > (n.hole ? holeLives + 8.0f : 6.0f) && ! surprises.hold)
            return endNova();
    }
    n.threads += seconds * (0.10f + 1.5f * std::pow (n.held, 2.5f));

    // t = seconds since the blast
    const float h = n.held, t = n.burst - dark;
    const bool collapsing = n.burst < 0.0f, blown = ! collapsing && t >= 0.0f;
    n.look = { n.x, n.y, 0.0f, 1.0f };
    n.shell = {};
    n.fall = { n.x, n.y, 0.0f, 0.0f };
    n.newGas = 0.0f;
    if (collapsing)
    {
        const float fallen = std::pow (smooth (h * 1.05f), 1.5f);
        n.look = { n.x, n.y, fallen, smooth ((h - 0.982f) / 0.018f) };
        n.newGas = 1.0f - fallen;
        n.fall = { n.x, n.y, 1.7f * fallen * n.on, (0.9f * smooth (h / 0.35f) + 1.5f * h * h) * n.on };
        if (n.isFromHeart)   // four times quicker, so it pulls harder
            n.fall = { n.x, n.y, 0.5f + 4.0f * fallen, 0.2f + 1.5f * h * h };
    }
    else if (blown)
    {
        n.look = { n.x, n.y, 0.92f * std::pow (1.0f - smooth (t / 2.6f), 1.6f), 0.0f };
        n.shell = { 1.9f * (1.0f - std::exp (-t / 1.15f)), 1.15f * std::exp (-t / 0.95f) * smooth (t / 0.12f), std::exp (-t / 0.6f) * (surprises.calm ? 0.3f : 1.0f) };
        n.newGas = smooth (t / 0.9f);
        n.fall = { n.x, n.y, -2.6f * std::exp (-t / 0.7f), 1.5f * std::exp (-t / 1.6f) };   // thrown out, still turning
    }
    if (blown && n.hole)
        feedHole (sound, t, seconds);

    const float size = 1.0f - 0.93f * std::pow (smooth (h), 1.2f);
    n.star = { n.x, n.y, std::min (0.92f, aspect * 0.36f) * size, 0.25f * size, 0.20f, 1.0f, std::fmod (n.turn, 6.2832f),
               collapsing ? n.on * smooth (h / 0.08f) * (1.0f - smooth ((h - 0.985f) / 0.015f)) : 0.0f };
    if (n.isFromHeart)   // the star belongs to the logo
        n.star.light = 0.0f;
    n.starSize = 6.0f * h * h;
}

// Too much mass: the gas falls back and turns around the star that is left, and the hole opens in it.
// At the end the ring unwinds and is the nebula again.
void NebulaRenderer::feedHole (const Hearing& sound, float t, float seconds)
{
    auto& n = *nova;
    auto& hole = *n.hole;
    const float ending = t - holeLives, ring = smooth ((t - 0.8f) / 1.8f), out = smooth (ending / 4.5f);
    hole.mass = smooth ((t - 1.9f) / 1.7f) * (1.0f - smooth (ending / 3.2f));
    hole.star = glint (t - 1.85f) + 0.8f * glint (ending - 2.75f);
    hole.inner = ending > 0.0f ? 2.1f + 6.0f * smooth ((ending - 1.4f) / 4.0f) : 2.1f + 7.0f * (1.0f - smooth ((t - 0.9f) / 2.0f));
    hole.gas = ring * (1.0f - smooth ((ending - 1.2f) / 4.0f));
    hole.turn += seconds * (1.0f + 1.2f * sound.level);
    hole.flare = std::max (! sound.attacks.empty() && t > 2.0f ? 1.0f : 0.0f, hole.flare * std::exp (-seconds * 4.5f));

    n.newGas *= 1.0f - 0.25f * ring * (1.0f - out);
    n.fall[2] += 0.50f * ring * (1.0f - smooth (ending / 1.5f)) - 0.22f * smooth (ending / 1.5f) * (1.0f - smooth ((ending - 2.0f) / 4.0f));
    n.fall[3] += 0.80f * ring * (1.0f - smooth (ending / 6.0f));
}

// Another silhouette: other places in the structures, another part of the noise, one that lets enough light through.
void NebulaRenderer::reform (const Controls& controls)
{
    const bool resting = rest.amount > 0.5f;
    const float size = unit (std::log (std::max (5.0f, controls.sizeMs) / 5.0f) / std::log (400.0f));
    const float density = std::log2 (std::clamp (controls.density, 0.5f, 64.0f) * 2.0f) / 7.0f;
    for (const auto* field : { &matter, &marks, &halo, &origins, &velocity, &waves })
        wipe (*field);
    const auto any = [this] { return random() * 2.0f - 1.0f; };
    for (int attempt = 0; attempt < 24; ++attempt)
    {
        turn = random() * 60.0f;
        otherPart = {};
        for (float& v : otherPart)
            v = resting ? 0.0f : any();
        if (resting)
            for (float& v : rest.timbre)
                v = 0.8f * any();
        const auto& timbre = resting ? rest.timbre : hearing.timbre;
        for (size_t i = 0; i < seed.size(); ++i)
            seed[i] = timbre[i] * 1.3f + otherPart[i];
        rest.rich = richness (timbre, formations, size, density);
        if (std::abs (std::log (rest.rich / 4.5f)) < 0.45f)
            break;
    }
    rest.age = rest.gas = rest.gasBefore = 0.0f;
    bursts.assign (1, { nova->x, nova->y, 0.30f, 9.0f, 0.0f });
}

void NebulaRenderer::endNova()
{
    nova.reset();
    dropField (unbent);
    dropField (bent);
    // The black hole costs more than the nebula. A computer that was too slow for it may well draw the nebula in full.
    if (quality != usualQuality)
        changeQuality (usualQuality);
}

void NebulaRenderer::wipe (const Field& field)
{
    gl.ClearColor (0.0f, 0.0f, 0.0f, 0.0f);
    for (const unsigned framebuffer : field.framebuffer)
    {
        gl.BindFramebuffer (NEBULA_GL_FRAMEBUFFER, framebuffer);
        gl.Clear (NEBULA_GL_COLOR_BUFFER_BIT);
    }
}

// It comes in from one side and leaves by the other, never on the same line twice.
bool NebulaRenderer::shootingStar()
{
    if (comet || nova || orbit || opening || surprises.hold)
        return false;
    const float side = random() < 0.5f ? -1.0f : 1.0f, x = side * aspect * (0.40f + 0.06f * random()), y = 0.20f + 0.20f * random();
    const float down = 0.28f + 0.28f * random(), cross = 2.2f + 0.7f * random();
    comet = Comet { { x, y, -x, y - down }, 0.0f, cross, 0.02f + 0.05f * random(), 1.0f };
    return true;
}

void NebulaRenderer::fly (float seconds)
{
    if (! comet)
        return;
    comet->age += seconds;
    if (nova)
        comet->light *= std::exp (-seconds * 6.0f);
    if (comet->age > comet->cross + 4.0f)
        comet.reset();
}

// The visitors of the calendar. They wait for the opening to end, and a supernova sends them away until it is over.
void NebulaRenderer::welcome (float seconds)
{
    auto& g = guests;
    const auto& asked = surprises.visitors;
    const bool isFree = ! orbit && ! nova;
    const auto ease = [&] (float& value, float goal, float time) { value += (goal - value) * (1.0f - std::exp (-seconds / time)); if (std::abs (value - goal) < 0.0005f) value = goal; };
    // The heart is born in about a minute and fades much faster.
    ease (g.heart, isFree ? asked.heart : 0.0f, isFree && asked.heart > 0.0f ? 14.0f : 0.8f);
    ease (g.ring, isFree ? asked.ring : 0.0f, 0.8f);
    ease (g.comet, isFree ? asked.comet : 0.0f, 0.8f);
    ease (g.leanX, asked.leanX, 6.0f);
    ease (g.leanY, asked.leanY, 6.0f);
    g.ringAge = g.ring > 0.0f ? std::fmod (g.ringAge + seconds, ringEvery) : 0.0f;
    g.cometAge = g.comet > 0.0f ? std::fmod (g.cometAge + seconds, cometEvery) : 0.0f;
    // It stays in the heart of the gas, slowly enough not to be seen moving.
    if (! std::exchange (g.placed, true))
    {
        g.x = eyeX;
        g.y = eyeY;
    }
    g.x += (eyeX - g.x) * (1.0f - std::exp (-seconds / 5.0f));
    g.y += (eyeY - g.y) * (1.0f - std::exp (-seconds / 5.0f));
}

float NebulaRenderer::heartNow() const { return guests.heart * (1.0f + 0.10f * std::sin (time * 0.55f)); }

std::array<float, 2> NebulaRenderer::ringNow() const
{
    const float t = guests.ringAge - 4.0f;
    if (guests.ring <= 0.0f || t <= 0.0f || t >= ringLives)
        return {};
    return { 0.03f + 0.62f * (1.0f - std::exp (-t / 34.0f)), guests.ring * smooth (t / 7.0f) * (1.0f - smooth ((t - 0.45f * ringLives) / (0.55f * ringLives))) };
}

std::array<float, 4> NebulaRenderer::cometNow() const
{
    const float along = (guests.cometAge - 3.0f) / cometCrosses;
    if (guests.comet <= 0.0f || along <= 0.0f || along >= 1.0f)
        return {};
    // From the right to the left, on a wide curve.
    const float u = 1.0f - 2.0f * along;
    return { u * (aspect * 0.5f + 0.25f), 0.08f - 0.13f * u * u, 0.35f + 0.65f * guests.comet, guests.comet };
}

// The picture goes into a field first, because the hole bends the light of all of it.
void NebulaRenderer::showHole (unsigned framebuffer, int width, int height)
{
    const auto& n = *nova;
    const auto& hole = *n.hole;
    begin (warp, { { "F", unbent.texture[0] }, { "N", noise, true } });
    gl.Uniform4f (uniform ("place"), n.x, n.y, hole.mass, hole.star);
    gl.Uniform2f (uniform ("disc"), hole.inner, hole.gas);
    gl.Uniform4f (uniform ("live"), hearing.level, hole.flare, hearing.low, hole.turn);
    gl.Uniform1f (uniform ("sky"), sky);
    if (quality > 0)
    {
        // Half as wide and high on a slow graphics card, then copied.
        if (bent.width != (width + 1) / 2 || bent.height != (height + 1) / 2)
        {
            makeField (bent, (width + 1) / 2, (height + 1) / 2);
            return showHole (framebuffer, width, height);
        }
        end (bent);
        begin (advect, { { "F", bent.texture[0] }, { "V", velocity.texture[0] } });
        gl.Uniform1f (uniform ("dt"), 0.0f);
        gl.Uniform4f (uniform ("keep"), 1.0f, 1.0f, 1.0f, 1.0f);
    }
    gl.BindFramebuffer (NEBULA_GL_FRAMEBUFFER, framebuffer);
    gl.Viewport (0, 0, width, height);
    gl.DrawArrays (NEBULA_GL_TRIANGLES, 0, 3);
}

// The part of the supernova that fills the window: threads of gas drawn in from everywhere, then the blast. Light only, added to what is there.
void NebulaRenderer::drawOverWindow (unsigned framebuffer, int width, int height, const View& view)
{
    const bool collapsing = nova && nova->burst < 0.0f;
    const float t = nova && ! collapsing ? nova->burst - dark : -1.0f;
    if (programs[blast].id == 0 || ! nova || view.height <= 0.0f || (! collapsing && (t < 0.0f || nova->burst > 5.0f)))
        return;
    const auto& n = *nova;
    gl.BindVertexArray (vertexArray);
    for (const auto feature : { NEBULA_GL_DEPTH_TEST, NEBULA_GL_SCISSOR_TEST, NEBULA_GL_CULL_FACE, NEBULA_GL_STENCIL_TEST })
        gl.Disable (feature);
    gl.ColorMask (NEBULA_GL_TRUE, NEBULA_GL_TRUE, NEBULA_GL_TRUE, NEBULA_GL_TRUE);
    begin (blast, { { "N", noise, true } });
    gl.Uniform2f (uniform ("star"), view.left + view.width * 0.5f + n.x * view.height, view.bottom + view.height * 0.5f + n.y * view.height);
    gl.Uniform1f (uniform ("unit"), view.height);
    gl.Uniform1f (uniform ("hold"), collapsing && ! n.isFromHeart ? n.held * n.on : 0.0f);
    gl.Uniform1f (uniform ("heart"), n.isFromHeart ? 1.0f : 0.0f);
    gl.Uniform1f (uniform ("phase"), n.threads);
    gl.Uniform1f (uniform ("t"), t);
    gl.Uniform1f (uniform ("sky"), sky);
    gl.Uniform1f (uniform ("calm"), surprises.calm ? 1.0f : 0.0f);
    gl.BindFramebuffer (NEBULA_GL_FRAMEBUFFER, framebuffer);
    gl.Viewport (0, 0, width, height);
    gl.Enable (NEBULA_GL_BLEND);
    gl.BlendFunc (NEBULA_GL_ONE, NEBULA_GL_ONE_MINUS_SRC_COLOR);
    gl.DrawArrays (NEBULA_GL_TRIANGLES, 0, 3);
    gl.Disable (NEBULA_GL_BLEND);
    gl.BlendFunc (NEBULA_GL_ONE, 0);   // as OpenGL has it at the start
    gl.UseProgram (0);
    gl.BindVertexArray (0);
    gl.ActiveTexture (NEBULA_GL_TEXTURE0);
}

Stage NebulaRenderer::stage() const
{
    Stage s;
    const auto far = cometNow();
    s.seen = { guests.heart, ringNow()[1], std::abs (far[0]) < 0.42f * aspect ? far[3] : 0.0f, guests.leanX, guests.leanY };
    if (! nova && heart)
    {
        s.running = true;
        s.controls = heartLeaves (heart->charge * heart->on);
        s.logo = 1.0f;
        s.heart = heart->isHeld ? heart->charge : 0.0f;
    }
    if (! nova)
        return s;
    const auto& n = *nova;
    const float t = n.burst - dark, returned = smooth (t - 2.3f);
    s.running = true;
    s.isFromHeart = n.isFromHeart;
    s.exploded = n.burst >= 0.0f;
    s.controls = s.exploded ? returned : 1.0f - smooth ((n.held - 0.06f) / 0.4f);
    s.logo = s.exploded ? returned : 1.0f - smooth ((n.held - 0.55f) / 0.35f);
    s.reachable = s.exploded ? returned >= 0.5f : n.held <= 0.3f;
    if (s.exploded && t >= 0.0f && t < 1.5f && ! surprises.calm)
    {
        const float much = shaking * std::exp (-t / 0.3f);
        s.shakeX = much * std::sin (t * 71.0f);
        s.shakeY = 0.7f * much * std::sin (t * 89.0f + 1.0f);
    }
    if (n.isFromHeart && ! s.exploded)
    {
        s.controls = heartLeaves (1.0f);
        s.logo = 1.0f - smooth (n.held / 0.7f);
        s.reachable = false;
    }
    else if (! s.exploded)
    {
        s.starTurn = std::fmod (n.turn, 6.2832f);
        s.starAway = std::min (1.0f, n.on * 1.05f);
    }
    return s;
}

} // namespace nebula::visual
