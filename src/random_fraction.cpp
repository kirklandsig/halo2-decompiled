// @flags /O2 /Gr
/* Draws a random fraction from a seed for callers such as actor behavior and projectile creation.
   Like random_next_real in real_math_types.h, it can return both 0 and 1.
   It is marked inline to match the original's code in its callers. */

#include "globals.h"

#define k_random_fraction_scale (1.f / 65535.f)

// Steps the seed and returns a random number from 0 to 1.
// @retail 0x259a0
inline real random_draw_fraction(dword *seed)
{
	*seed = k_random_multiplier * *seed + k_random_increment;
	return (real)(*seed >> (long)k_random_result_shift) * k_random_fraction_scale;
}
