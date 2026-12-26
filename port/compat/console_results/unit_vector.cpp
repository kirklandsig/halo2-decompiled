// Check the length and direction returned by the lighting code.
// The shared cases distinguish rounding at the root from rounding each sum.

#include "../../../src/render_light_setup.cpp"
#include "check.h"
#include "unit_vectors.h"

static void port_test(void)
{
	port_normal(vector3f_normalize_get_length, "a vector made unit length");
}
