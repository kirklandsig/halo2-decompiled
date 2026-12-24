// @flags /O2 /GL-
// Havok: initialize a motion's factors and saved state after its base pose.
#include "havok_diagonal_motion.h"

// Advances a body with diagonal inertia using the mean velocities, then adopts the final solver velocities.
// @retail 0x31ad80
c_havok_diagonal_inertia_motion::c_havok_diagonal_inertia_motion(void const *position, void const *orientation)
	: c_havok_motion_dispatch_base(position,orientation)
{
	accumulated_force = _mm_setzero_ps();
	accumulated_torque = _mm_setzero_ps();
	saved_linear = _mm_setzero_ps();
	saved_angular = _mm_setzero_ps();
	// The shared base currently models this floating-point field as a word.
	scalar_inverse_inertia = (long)0xbf800000;
}
