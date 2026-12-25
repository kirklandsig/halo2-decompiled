/* Random fractions drawn from a caller's seed. */

#ifndef RANDOM_FRACTION_H
#define RANDOM_FRACTION_H

#include "base_definitions.h"

/* Steps the seed and returns a random number from 0 to 1. */
real __fastcall random_draw_fraction(dword *seed);

#endif
