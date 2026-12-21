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
        e.setParams ({ .sizeMs = 20.0f + 30.0f * static_cast<float> (i), .density = 60, .texture = 1 });
        e.process (io, 2, io, 2, 4800);
    }
    e.reset();
    watching = false;
    CHECK (e.grainsStarted() == 0);
    CHECK (allocations == 0);
}
