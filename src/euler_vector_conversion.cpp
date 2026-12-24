// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "vector_magnitudes.h"

void matrix4x3_from_euler_angles(real a, real b, real c, transform4x3f *out);

// Turns three rotation angles into a forward and an up vector.
// @retail 0x11df60
void angles_get_forward_and_up(vector3f const *rotation,
	vector3f *forward, vector3f *up)
{
	transform4x3f matrix;
	matrix4x3_from_euler_angles(rotation->i, rotation->j, rotation->k, &matrix);
	*forward = matrix.forward;
	*up = matrix.up;
}

// Turns a yaw and a pitch angle into a forward and an up vector.
// @retail 0x11dfb0
void yaw_pitch_get_forward_and_up(vector3f *forward, vector3f *up,
	vector2f const *rotation)
{
	transform4x3f matrix;
	matrix4x3_from_euler_angles(rotation->i, rotation->j, 0.f, &matrix);
	*forward = matrix.forward;
	*up = matrix.up;
}
