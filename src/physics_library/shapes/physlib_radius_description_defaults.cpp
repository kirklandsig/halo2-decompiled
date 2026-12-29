// @flags /O2 /GL-
// Convex shape descriptions that have a radius share an initial value of 0.05.
#include "physlib_shape_descriptions.h"

float g_physlib_default_convex_radius = 0.05f;

// @retail 0x2df1a0
s_physlib_radius_description::s_physlib_radius_description()
{
	radius = g_physlib_default_convex_radius;
}
