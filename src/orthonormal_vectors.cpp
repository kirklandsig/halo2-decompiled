// @flags /O2 /arch:SSE /Gr
/* ORTHONORMAL_VECTORS.CPP: the check that two vectors form an orthonormal pair
   (for biped_camera_apply_pitch_offset) */

#include "base_definitions.h"
#include "real_math_types.h"

inline bool vector3f_is_unit_length(vector3f const *vector);
__declspec(noinline) bool real_is_nearly_equal(real a, real b);

// Tells whether two vectors have unit length and are perpendicular.
// @retail 0xa74c0
bool vectors_are_orthonormal(vector3f const *forward, vector3f const *up)
{
	return vector3f_is_unit_length(forward) && vector3f_is_unit_length(up) && real_is_nearly_equal(dot3f(forward, up), 0.0f);
}
