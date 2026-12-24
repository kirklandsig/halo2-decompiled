// @flags /O2 /GL-
#include "sphere_motion.h"
// Havok (third-party physics library): keeps the reciprocal of the largest
// diagonal element of a 3x3 matrix stored in rows of four floats (0 when
// that element is not positive).

inline float havok_sphere_inertia_maximum(float a, float b)
{
	return a > b ? a : b;
}

// @retail 0x319a50
void c_havok_sphere_motion::set_inertia(float const *rows)
{
	float const largest = havok_sphere_inertia_maximum(havok_sphere_inertia_maximum(rows[0], rows[5]), rows[10]);
	if (largest > 0.0f)
	{
		reciprocal = 1.0f / largest;
	}
	else
	{
		reciprocal = 0.0f;
	}
}
