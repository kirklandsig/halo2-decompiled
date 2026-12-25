// @flags /O2 /Ob1 /arch:SSE /Gr
/* Finds the axis along which a vector is longest. For the normal of a plane this is the axis along which to
   project the plane to two dimensions. */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

enum
{
	_vector_axis_i = 0,
	_vector_axis_j,
	_vector_axis_k
};

__declspec(noinline) short vector3f_get_dominant_axis(vector3f const *vector);

// Returns the index (0 to 2) of the component with the largest absolute value. Of equal ones the last counts.
// @retail 0x120850
inline short vector3f_get_dominant_axis(vector3f const *vector)
{
	real abs_i = (real)fabs(vector->i);
	real abs_j = (real)fabs(vector->j);
	real abs_k = (real)fabs(vector->k);

	if (abs_k >= abs_j && abs_k >= abs_i)
		return _vector_axis_k;
	if (abs_j >= abs_i)
		return _vector_axis_j;
	return _vector_axis_i;
}