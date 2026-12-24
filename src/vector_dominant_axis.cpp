// @flags /O2 /Ob1 /arch:SSE /Gr
/* VECTOR_DOMINANT_AXIS.CPP */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

__declspec(noinline) short vector3f_get_dominant_axis(vector3f const *v);

// Returns the index of the vector's component with the largest absolute value.
// @retail 0x120850
inline short vector3f_get_dominant_axis(vector3f const *v)
{
	real x = (real)fabs(v->i);
	real y = (real)fabs(v->j);
	real z = (real)fabs(v->k);

	if (z >= y && z >= x)
		return 2;
	if (y >= x)
		return 1;
	return 0;
}