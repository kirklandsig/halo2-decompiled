// @flags /O2 /Gr
/* A random fraction drawn from a seed. random_next_real in real_math_types.h does the same and is expanded in
   place; some callers call this function instead. It is marked inline to match the original's code in its
   callers. */

#include "globals.h"

#define k_random_fraction_scale (1.f / 65535.f)

// Steps the seed and returns a random number from 0 to 1.
// @retail 0x259a0
inline real random_draw_fraction(dword *seed)
{
	*seed = k_random_multiplier * *seed + k_random_increment;
	return (real)(*seed >> (long)k_random_result_shift) * k_random_fraction_scale;
}
