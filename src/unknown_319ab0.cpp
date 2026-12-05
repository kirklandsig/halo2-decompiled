// @flags /O2 /GL-
#include "sphere_motion.h"
// Havok (third-party physics library): setting a value to the smallest of
// three in a description.

struct info_319ab0
{
	float first;
	char unknown4[0x10];
	float second;
	char unknown18[0x10];
	float third;
};

static inline float minimum_319ab0(float a, float b)
{
	return a < b ? a : b;
}

// @retail 0x319ab0
void class_311890::set_inverse_inertia(info_319ab0 const *info)
{
	field_10 = minimum_319ab0(minimum_319ab0(info->first, info->second), info->third);
}
