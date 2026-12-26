/* A random real between two bounds. The cast is written this way to match the original's code. */

#include "base_definitions.h"
#include "real_math_types.h"

// Steps the seed and interpolates between the bounds. The random fraction can be 0 or 1.
// file and line have no effect.
// @retail 0x259d0
inline real random_real_between(dword *seed, char const *file, long line, real lower_bound, real upper_bound)
{
	real fraction = random_next_real(seed, file, line);
	return (real)(lower_bound + (upper_bound - lower_bound) * fraction);
}
