// @flags /O2 /GL-
// The constructor of the motion for a body with diagonal inertia, one moment of inertia for each body axis.
// The body starts at the supplied pose with no accumulated force or torque and no saved velocities.
#include "physlib_diagonal_motion.h"

// @retail 0x31ad80
c_physlib_diagonal_inertia_motion::c_physlib_diagonal_inertia_motion(void const *position, void const *orientation)
	: c_physlib_motion_dispatch_base(position, orientation)
{
	force = _mm_setzero_ps();
	torque = _mm_setzero_ps();
	saved_linear = _mm_setzero_ps();
	saved_angular = _mm_setzero_ps();
	// This constructor sets the base class's scalar inverse inertia to -1.0 by its bit pattern.
	// Only the sphere motions read that scalar. This motion keeps its inverse moments in diagonal.
	scalar_inverse_inertia = (long)0xbf800000;
}
