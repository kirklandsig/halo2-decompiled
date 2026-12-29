// Checks vector3f_normalize_get_length, the game's shared function that scales a vector to unit length and returns
// its original length. For a length below 0.0001 it leaves the vector unchanged and returns zero.
// The file that sets up the lights defines this function.
// The shared cases distinguish rounding at the root from rounding each sum.

#include "../../../src/rendering/render_light_setup.cpp"
#include "check.h"
#include "unit_vectors.h"

static void port_test(void)
{
	port_normal(vector3f_normalize_get_length, "a vector made unit length");
}
