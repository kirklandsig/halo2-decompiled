// @flags /O2 /GL-
// Sphere motion uses the largest diagonal entry of the inertia tensor for all three axes.
// Each column occupies four floats, placing the diagonal at indices 0, 5 and 10.
#include "sphere_motion.h"

inline float havok_sphere_inertia_maximum(float a, float b)
{
	return a > b ? a : b;
}

// Sets the sphere's inverse inertia to the reciprocal of the largest diagonal entry.
// A nonpositive maximum gives zero inverse inertia.
// @retail 0x319a50
void c_havok_sphere_motion::set_inertia(float const *columns)
{
	float const largest = havok_sphere_inertia_maximum(havok_sphere_inertia_maximum(columns[0], columns[5]), columns[10]);
	if (largest > 0.0f)
	{
		inverse_inertia = 1.0f / largest;
	}
	else
	{
		inverse_inertia = 0.0f;
	}
}
