// @flags /O2 /GL-
// The smallest diagonal entry of the inverse inertia tensor sets the sphere's response about every axis.
#include "sphere_motion.h"

struct s_havok_inverse_inertia_diagonal
{
	float first;
	char unknown4[0x10];
	float second;
	char unknown18[0x10];
	float third;
};

static inline float havok_sphere_inverse_inertia_minimum(float a, float b)
{
	return a < b ? a : b;
}

// @retail 0x319ab0
void c_havok_sphere_motion::set_inverse_inertia(s_havok_inverse_inertia_diagonal const *info)
{
	scalar_inverse_inertia = havok_sphere_inverse_inertia_minimum(
		havok_sphere_inverse_inertia_minimum(info->first, info->second), info->third);
}
