// @flags /O2 /GL-
// The motion stores inverse mass in inverse_mass for the integrator and in diagonal[3] for the solver.
// Unlike the base setter, this requires nonzero mass.
#include "physlib_diagonal_motion.h"

// @retail 0x31aaa0
void c_physlib_diagonal_inertia_motion::set_mass(float mass)
{
	set_inverse_mass(1.0f / mass);
}
