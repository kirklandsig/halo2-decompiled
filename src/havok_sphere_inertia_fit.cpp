// @flags /O2 /GL-
// Sphere motion uses the largest diagonal entry of the inertia tensor for all three axes.
// Each row of the 3 by 3 tensor occupies four floats.
#include "sphere_motion.h"

inline float havok_sphere_inertia_maximum(float a, float b)
{
	return a > b ? a : b;
}

// A nonpositive maximum gives zero inverse inertia.
// @retail 0x319a50
void c_havok_sphere_motion::set_inertia(float const *rows)
{
	float const largest = havok_sphere_inertia_maximum(havok_sphere_inertia_maximum(rows[0], rows[5]), rows[10]);
	if (largest > 0.0f)
	{
		inverse_inertia = 1.0f / largest;
	}
	else
	{
		inverse_inertia = 0.0f;
	}
}
