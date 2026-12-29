// @flags /O2 /GL-
// Gives the corners of a box volume of the physics world, the lower one first.
#include "physlib_bounds_volume.h"

// @retail 0x30b110
void c_contact_query_bounds_volume::get_bounds(__m128 *out) const
{
	out[0] = bounds[0];
	out[1] = bounds[1];
}
