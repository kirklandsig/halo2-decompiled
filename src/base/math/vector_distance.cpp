/* The distance between two points. The terms stand in this order to match the original's code. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

__inline real square_root(real value)
{
	return (real)sqrt(value);
}

// @retail 0x3ea30
inline real distance3d(point3f const *from, point3f const *to)
{
	vector3f displacement;
	vector3d_from_points3d(from, to, &displacement);
	return square_root(displacement.k * displacement.k + displacement.j * displacement.j + displacement.i * displacement.i);
}
