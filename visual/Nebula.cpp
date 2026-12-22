#include "Nebula.h"

#include <algorithm>
#include <cmath>

namespace nebula::visual
{

// Keeps the newest samples. High sample rates are averaged down, so the analysis always sees about 44 to 48 kHz.
void Nebula::take (const float* samples, int count)
{
    const int most = Listener::blockSize * divide;
    if (count > most)
    {
        samples += count - most;
        count = most;
    }
    for (int i = 0; i < count; ++i)
    {
        sum += std::isfinite (samples[i]) ? samples[i] : 0.0f;
        if (++inSum < divide)
            continue;
        recent[(size_t) head] = sum / (float) divide;
        head = (head + 1) % Listener::blockSize;
        sum = 0.0f;
        inSum = 0;
    }
}

void Nebula::render (const Input& input, unsigned framebuffer, int width, int height)
{
    if (input.sampleRate > 0.0 && input.sampleRate != preparedRate)
    {
        preparedRate = input.sampleRate;
        divide = std::max (1, (int) std::lround (preparedRate / 48000.0));
        listener.prepare (preparedRate / divide);
        recent.fill (0.0f);
        sum = 0.0f;
        inSum = head = 0;
    }
    if (preparedRate <= 0.0)
        return;
    if (input.mono != nullptr)
        take (input.mono, input.numSamples);
    std::rotate_copy (recent.begin(), recent.begin() + head, recent.end(), ordered.begin());

    const float seconds = std::clamp (input.seconds, 0.001f, 0.25f);
    const auto& sound = listener.hear (ordered.data(), seconds);
    const std::span grains { input.grains, input.grains != nullptr ? (size_t) std::max (0, input.numGrains) : 0 };
    renderer.draw (sound, grains, input.controls, input.signature, input.surprises, seconds, std::max (0.001f, input.expectedSeconds), framebuffer, width, height);
}

} // namespace nebula::visual
