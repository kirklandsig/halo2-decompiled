// @flags /O2 /GL-
// Sphere motion uses one inverse inertia for all axes, even for bodies whose moments of inertia
// are only nearly equal. The smallest inverse corresponds to the largest moment of inertia.
#include "sphere_motion.h"

// The matrix has three columns of four floats. Only its diagonal matters to a sphere.
struct s_physlib_inverse_inertia_diagonal
{
	float first;
	char bytes_after_first[0x10];
	float second;
	char bytes_after_second[0x10];
	float third;
};

static inline float physlib_sphere_inverse_inertia_minimum(float a, float b)
{
	return a < b ? a : b;
}

// Takes the smallest of the three diagonal entries as the inverse inertia about every axis.
// @retail 0x319ab0
void c_physlib_sphere_motion::set_inverse_inertia(s_physlib_inverse_inertia_diagonal const *info)
{
	scalar_inverse_inertia = physlib_sphere_inverse_inertia_minimum(
		physlib_sphere_inverse_inertia_minimum(info->first, info->second), info->third);
}
