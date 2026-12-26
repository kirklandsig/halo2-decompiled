/* The distance between two points and a random number between two bounds. The order of the terms in
   distance3d and the cast in random_real_between are written this way to match the original's code. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

__inline real square_root(real value)
{
	return (real)sqrt(value);
}

__inline vector3f *subtract_points3f(point3f const *from, point3f const *to, vector3f *result)
{
	result->i = to->x - from->x;
	result->j = to->y - from->y;
	result->k = to->z - from->z;
	return result;
}

// @retail 0x3ea30
inline real distance3d(point3f const *from, point3f const *to)
{
	vector3f displacement;
	subtract_points3f(from, to, &displacement);
	return square_root(displacement.k * displacement.k + displacement.j * displacement.j + displacement.i * displacement.i);
}

// Steps the seed and returns a random number between the two bounds. file and line have no effect.
// @retail 0x259d0
inline real random_real_between(dword *seed, char const *file, long line, real lower_bound, real upper_bound)
{
	real random = random_next_real(seed, file, line);
	return (real)(lower_bound + (upper_bound - lower_bound) * random);
}
