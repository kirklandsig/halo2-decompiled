// @flags /O2 /arch:SSE /Gr
/* The check that a forward and an up vector form an orthonormal pair. The cameras, the simulation objects
   and the resource requests use it on the directions they compute or receive. */

#include "base_definitions.h"
#include "real_math_types.h"

inline bool vector3f_is_unit_length(vector3f const *vector);
__declspec(noinline) bool real_is_nearly_equal(real a, real b);

// Tells whether two vectors have unit length and are perpendicular. The squared lengths may be off by
// 0.001, and so may the dot product.
// @retail 0xa74c0
bool vectors_are_orthonormal(vector3f const *forward, vector3f const *up)
{
	return vector3f_is_unit_length(forward) && vector3f_is_unit_length(up) && real_is_nearly_equal(dot3f(forward, up), 0.0f);
}
