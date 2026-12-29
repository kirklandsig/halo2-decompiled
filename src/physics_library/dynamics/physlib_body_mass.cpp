// @flags /O2 /arch:SSE /Gr
// The mass of a rigid body. The physics stores its reciprocal, the inverse mass, which is zero for a body
// that no force can move.

#include "physlib_body_mass.h"

real const k_real_zero = 0.0f;

// Returns the body's mass from the inverse mass stored in its motion.
// Both accessors return zero for zero inverse mass.
// @retail 0x183dc0 standard
inline real s_body_mass_view::get_body_mass() const
{
	real inverse_mass = motion->inverse_mass;

	return (inverse_mass != k_real_zero) ? 1.0f / inverse_mass : k_real_zero;
}

// Returns the mass from the inverse mass in this motion itself, or zero if that is zero.
// @retail 0x183df0
real s_motion_mass_view::get_body_mass() const
{
	real body_inverse_mass = inverse_mass;

	if (body_inverse_mass == k_real_zero)
	{
		return k_real_zero;
	}

	return 1.0f / body_inverse_mass;
}
