// @flags /O2 /arch:SSE /Gr
/* Turns rotations given as angles into the forward and up vectors of the same orientation. */

#include "base_definitions.h"
#include "vector_magnitudes.h"
#include "euler_vector_conversion.h"
#include "matrix4x3.h"

// Turns yaw, pitch and roll, the components i, j and k in radians, into forward and up vectors.
// @retail 0x11df60
void angles_get_forward_and_up(vector3f const *rotation,
	vector3f *forward, vector3f *up)
{
	transform4x3f matrix;
	matrix4x3_from_euler_angles(rotation->i, rotation->j, rotation->k, &matrix);
	*forward = matrix.forward;
	*up = matrix.up;
}

// Turns yaw and pitch, the components i and j in radians, into forward and up vectors with zero roll.
// @retail 0x11dfb0
void yaw_pitch_get_forward_and_up(vector3f *forward, vector3f *up,
	vector2f const *rotation)
{
	transform4x3f matrix;
	matrix4x3_from_euler_angles(rotation->i, rotation->j, 0.f, &matrix);
	*forward = matrix.forward;
	*up = matrix.up;
}
