// @flags /O2 /GL- /GX
// Havok (third-party physics library): sets up the description that a box query volume is built from, with
// both of its corners zero.
#include <new>
#include "placed_query_shape.h"
#include "havok_box_volume_defaults.h"

// @retail 0x312310
c_contact_query_bounds_info::c_contact_query_bounds_info()
{
	bounds.minimum = _mm_setzero_ps();
	bounds.maximum = _mm_setzero_ps();
}

// Constructs a box volume description in the supplied memory. The type descriptor
// g_havok_box_volume_type uses this function to initialize descriptions.
// @retail 0x312330
void __cdecl havok_box_volume_initialize_description(void *memory)
{
	new (memory) c_contact_query_bounds_info;
}
