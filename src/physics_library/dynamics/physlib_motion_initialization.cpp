// @flags /O2 /GL- /GX
// A motion starts at rest with a unit sweep radius. Both ends of the center of mass path start
// at the supplied position, and the orientation quaternion sets the transform's axes.
#include "physlib_motion_base.h"

// @retail 0x3114d0 abstract
c_motion_dispatch::c_motion_dispatch(void const *position, void const *orientation)
{
	world_linear_velocity = _mm_setzero_ps();
	world_angular_velocity = _mm_setzero_ps();
	sweep_radius = 1.0f;
	linear_damping = 0;
	angular_damping = 0;
	local_centre_inverse_mass = _mm_setzero_ps();
	// Position and orientation each arrive as one four-lane vector.
	previous_centre_and_sweep = *(__m128 const *)position;
	angular_sweep_distance = 0.0f;
	world_centre_and_fraction = *(__m128 const *)position;
	transform_translation = *(__m128 const *)position;
	rotation = *(__m128 const *)orientation;
	transform_rotation.physlib_rotation_from_quaternion((__m128 const *)orientation);
	sweep_fraction = 0.0f;
}
