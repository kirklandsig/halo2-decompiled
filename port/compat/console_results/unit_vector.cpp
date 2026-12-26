// Checks the original length and the unit vector that the lighting code produces when it normalizes a vector.
// The shared cases distinguish rounding at the root from rounding each sum.

#include "../../../src/render_light_setup.cpp"
#include "check.h"
#include "unit_vectors.h"

static void port_test(void)
{
	port_normal(vector3f_normalize_get_length, "a vector made unit length");
}
