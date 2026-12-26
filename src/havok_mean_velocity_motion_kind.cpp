// @flags /O2 /GL-
// Havok identifies diagonal inertia motion that keeps the solver's mean velocities as kind 5.
#include "havok_diagonal_motion.h"

enum e_havok_motion_kind
{
	_motion_kind_mean_velocity = 5
};

// @retail 0x31a860
long c_havok_mean_velocity_motion::kind()
{
	return _motion_kind_mean_velocity;
}
