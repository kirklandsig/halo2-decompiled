// @flags /O2 /GL-
// A snapshot of a stationary body copies its pose, sweep and transform and zeroes both velocities.
#include "physlib_motion_accessors.h"

// @retail 0x31a7f0
void c_physlib_fixed_motion::snapshot_into(c_motion_dispatch *out) const
{
	out->rotation.value = rotation.value;
	out->world_linear_velocity = _mm_setzero_ps();
	out->world_angular_velocity = _mm_setzero_ps();
	out->previous_centre_and_sweep = previous_centre_and_sweep;
	out->world_centre_and_fraction = world_centre_and_fraction;
	out->transform.axes[0] = transform.axes[0];
	out->transform.axes[1] = transform.axes[1];
	out->transform.axes[2] = transform.axes[2];
	out->transform.position = transform.position;
}
