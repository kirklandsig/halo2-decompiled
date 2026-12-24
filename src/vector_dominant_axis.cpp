// @flags /O2 /Ob1 /arch:SSE /Gr
/* Finds the axis along which a vector is longest. For the normal of a plane this is the axis along which to
   project the plane to two dimensions. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

__declspec(noinline) short vector3f_get_dominant_axis(vector3f const *v);

// Returns the index (0 to 2) of the component with the largest absolute value. Of equal ones the last counts.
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