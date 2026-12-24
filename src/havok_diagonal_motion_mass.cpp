// @flags /O2 /GL-
// The motion stores inverse mass both on the body and alongside the three inverse moments of inertia.
#include "havok_diagonal_motion.h"

// @retail 0x31aaa0
void c_havok_diagonal_inertia_motion::set_mass(float value)
{
	set_inverse(1.0f / value);
}
