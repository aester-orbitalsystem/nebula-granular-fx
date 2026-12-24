#include "TestSupport.h"

#include <doctest.h>

#include <atomic>
#include <cstdlib>
#include <new>

namespace
{
std::atomic<bool> watching { false };
std::atomic<int> allocations { 0 };
}

void* operator new (std::size_t size)
{
    if (watching) ++allocations;
    if (void* p = std::malloc (size ? size : 1)) return p;
    throw std::bad_alloc();
}
void* operator new (std::size_t size, std::align_val_t align)
{
    if (watching) ++allocations;
    const auto a = static_cast<std::size_t> (align);
#ifdef _WIN32
    void* p = _aligned_malloc (size, a);
#else
    void* p = std::aligned_alloc (a, (size + a - 1) / a * a);
#endif
    if (p != nullptr) return p;
    throw std::bad_alloc();
}
static void freeAligned (void* p) noexcept
{
#ifdef _WIN32
    _aligned_free (p);
#else
    std::free (p);
#endif
}
void operator delete (void* p, std::align_val_t) noexcept { freeAligned (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept { freeAligned (p); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

TEST_CASE ("no memory allocation while processing")
{
    nebula::GrainEngine e;
    e.prepare ({});
    auto l = test::tone (110, 2), r = l;
    float* io[] { l.data(), r.data() };
    allocations = 0;
    watching = true;
    for (int i = 0; i < 20; ++i)
    {
        nebula::EngineParams p { .sizeMs = 20.0f + 30.0f * static_cast<float> (i), .density = 60, .pitchSemitones = i % 4 < 2 ? 3.0f : 0.0f, .texture = 1, .freeze = i % 3 == 1, .sync = i % 2 == 1, .algorithm = i % 12 < 4 ? nebula::Algorithm::drift : i % 12 < 8 ? nebula::Algorithm::orbit : i % 3 == 0 ? nebula::Algorithm::halo : i % 3 == 1 ? nebula::Algorithm::tide : nebula::Algorithm::afterimage, .drift = { .reachMs = 900, .wander = 1, .reverse = i % 2 == 0 },
                        .lfos = { { { .target = nebula::ModTarget::size, .rateHz = 9, .depth = 1 }, { .target = nebula::ModTarget::mix, .depth = 1 } } } ,
                        .shape = 0.8f, .reverse = 0.5f, .memory = i % 4 == 0 ? 0.0f : 1.0f, .stretch = i % 4 == 1 ? 0.0f : 0.5f, .orbit = { .radius = 1, .together = i % 8 == 5 }, .rangeMs = 300, .roam = 1, .width = i % 2 == 0 ? 2.0f : 1.0f, .pan = 0.3f, .monoLowHz = 100, .inGain = 2 };
        p.sift = { .on = i % 3 != 0, .size = 512 << (i % 4) };
        p.smear.on = i % 4 == 1;
        p.comb.on = i % 5 > 1;
        p.sink.on = i % 2 == 0;
        p.aurora.on = i % 7 > 2;
        p.recast.on = i % 6 > 1;
        e.setParams (p);
        e.setTransport ({ .bpm = 100.0 + i, .playing = i % 5 != 0, .position = i * 0.7 });
        if (i % 6 == 5)
            e.panic();
        e.process (io, 2, io, 2, 4800);
    }
    e.reset();
    watching = false;
    CHECK (e.grainsStarted() == 0);
    CHECK (allocations == 0);
}
