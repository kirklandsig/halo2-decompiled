// @flags /O2 /GL-
// Havok (third-party physics library): setting a value through its
// reciprocal.

#include "havok_diagonal_motion.h"

// @retail 0x31aaa0
void c_havok_diagonal_inertia_motion::set_mass(float value)
{
	set_inverse(1.0f / value);
}
