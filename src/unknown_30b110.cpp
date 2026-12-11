// @flags /O2 /GL-
// Havok (third-party physics library): copying out a pair of vectors.
#include "contact_query_bounds_30b480.h"

// @retail 0x30b110
void c_contact_query_bounds_volume::get_bounds(__m128 *out) const
{
	out[0] = bounds[0];
	out[1] = bounds[1];
}
