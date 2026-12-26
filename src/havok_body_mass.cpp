// @flags /O2 /arch:SSE /Gr

#include "havok_body_mass.h"

real const k_real_zero = 0.0f;

// Both accessors return zero for zero inverse mass. The body reaches the inverse mass through
// its motion pointer, while the motion itself stores it at offset 0x2c.
// @retail 0x183dc0 standard
inline real s_mass_owner::get_body_mass() const
{
	real inverse_mass = definition->inverse_mass;

	return (inverse_mass != k_real_zero) ? 1.0f / inverse_mass : k_real_zero;
}

// This object stores its own inverse mass.
// @retail 0x183df0
real s_mass_holder::get_body_mass() const
{
	real body_inverse_mass = inverse_mass;

	if (body_inverse_mass == k_real_zero)
	{
		return k_real_zero;
	}

	return 1.0f / body_inverse_mass;
}
