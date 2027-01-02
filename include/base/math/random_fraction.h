/* Random fractions drawn from a caller's seed. */

#ifndef RANDOM_FRACTION_H
#define RANDOM_FRACTION_H

#include "base_definitions.h"

#define k_random_word_maximum_real 65535.f

/* Advances the seed and scales its high 16 bits to [0, 1] at float precision. */
real __fastcall random_draw_fraction(dword *seed);

#endif
