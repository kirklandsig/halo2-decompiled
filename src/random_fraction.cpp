// @flags /O2 /Gr
/* A random fraction drawn from a seed. random_next_real in real_math_types.h does the same and is expanded in
   place; some callers call this function instead. It is marked inline to match the original's code in its
   callers. */

#include "base_definitions.h"

// Steps the seed and returns a random number from 0 to 1.
// @retail 0x259a0
inline real random_draw_fraction(dword *seed)
{
	*seed = 1664525 * *seed + 1013904223;
	return (real)(*seed >> 16) * (1.f / 65535.f);
}
