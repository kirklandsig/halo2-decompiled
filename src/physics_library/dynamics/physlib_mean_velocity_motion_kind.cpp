// @flags /O2 /GL-
// The physics library identifies diagonal inertia motion that keeps the solver's mean velocities as kind 5.
#include "physlib_diagonal_motion.h"
#include "physlib_motion_kinds.h"

// @retail 0x31a860
long c_physlib_mean_velocity_motion::kind()
{
	return _physlib_motion_kind_mean_velocity;
}
