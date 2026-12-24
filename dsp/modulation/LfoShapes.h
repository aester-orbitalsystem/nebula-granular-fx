#pragma once

#include "Lfo.h"

namespace nebula
{

// The value of an LFO, from -1 to 1, a number of cycles after the start of the song. `number` is 0 or 1, so that two
// living LFOs with the same settings go their own ways. It has no memory: the same place always gives the same value.
float lfoValue (const LfoParams&, std::size_t number, double cycles);

// The path that CHAOS follows, a number of cycles after the start of the song. Each axis goes from -1 to 1.
struct ChaosPlace { float side, height, depth; };
ChaosPlace chaosPlace (const LfoParams&, std::size_t number, double cycles);
// How much of `side` FLARE puts in the place of `height`.
float chaosTurn (float wild);

// Works out what the shapes need, once for all windows and engines. Call it before the audio thread needs a value.
void prepareLfoShapes();

} // namespace nebula
