// @flags /O2 /GL-
// A body with diagonal inertia starts at the supplied pose with no accumulated force, torque or saved motion.
#include "havok_diagonal_motion.h"

// @retail 0x31ad80
c_havok_diagonal_inertia_motion::c_havok_diagonal_inertia_motion(void const *position, void const *orientation)
	: c_havok_motion_dispatch_base(position,orientation)
{
	accumulated_force = _mm_setzero_ps();
	accumulated_torque = _mm_setzero_ps();
	saved_linear = _mm_setzero_ps();
	saved_angular = _mm_setzero_ps();
	// The base stores the bits of -1.0 in its scalar inverse inertia field.
	scalar_inverse_inertia = (long)0xbf800000;
}
