// @flags /O2 /arch:SSE /Gr
/* The check that a forward and an up vector form an orthonormal pair. The cameras, the simulation objects
   and the resource requests use it on the directions they compute or receive. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "orthonormal_vectors.h"

// vector3f_is_unit_length returns true if the squared length differs from one by less than 0.001.
// real_is_nearly_equal returns true if the two numbers differ by less than 0.001.
// The length checks are inlined and the tolerance comparison stays out of line to match the original's code.
inline bool vector3f_is_unit_length(vector3f const *vector);
__declspec(noinline) bool real_is_nearly_equal(real first, real second);

// Returns true if both vectors have unit length and are perpendicular within the tolerance.
// Each squared length must differ from 1 by less than 0.001, and the absolute dot product
// must be less than 0.001.
// @retail 0xa74c0
bool vectors_are_orthonormal(vector3f const *forward, vector3f const *up)
{
	return vector3f_is_unit_length(forward) && vector3f_is_unit_length(up) && real_is_nearly_equal(dot3f(forward, up), 0.0f);
}
