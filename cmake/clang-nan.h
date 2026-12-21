#pragma once

// Microsoft's NAN is a calculation that Clang rejects in constant expressions, and HarfBuzz uses it
// in one. This gives Clang its own constant instead.
#include <math.h>
#undef NAN
#define NAN __builtin_nanf ("")
