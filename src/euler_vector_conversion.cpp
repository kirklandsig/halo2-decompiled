// @flags /O2 /arch:SSE /Gr
/* Turns rotations given as angles into the forward and up vectors of the same orientation. */

#include "base_definitions.h"
#include "vector_magnitudes.h"

void matrix4x3_from_euler_angles(real a, real b, real c, transform4x3f *out);

// Takes the three angles in the order of matrix4x3_from_euler_angles.
// @retail 0x11df60
void angles_get_forward_and_up(vector3f const *rotation,
	vector3f *forward, vector3f *up)
{
	transform4x3f matrix;
	matrix4x3_from_euler_angles(rotation->i, rotation->j, rotation->k, &matrix);
	*forward = matrix.forward;
	*up = matrix.up;
}

// The same for a yaw (i) and a pitch (j), with the third angle 0.
// @retail 0x11dfb0
void yaw_pitch_get_forward_and_up(vector3f *forward, vector3f *up,
	vector2f const *rotation)
{
	transform4x3f matrix;
	matrix4x3_from_euler_angles(rotation->i, rotation->j, 0.f, &matrix);
	*forward = matrix.forward;
	*up = matrix.up;
}
