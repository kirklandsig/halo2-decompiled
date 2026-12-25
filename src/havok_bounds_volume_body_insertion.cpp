// @flags /O2 /GL-
// Havok (third-party physics library): adds a body to the list of bodies found in a box volume of the physics
// world.
#include "havok_bounds_volume.h"

// Each listener can change the previous answer. A duplicate found by the optional check is skipped
// even if the final answer allows it. Without the check, listeners always receive a false flag.
// @retail 0x30b2a0
void c_contact_query_bounds_volume::havok_bounds_volume_add_body(s_havok_bounds_volume_body *value, bool check)
{
	s_havok_prior_overlap_flag found;
	found.value = false;
	if (check)
	{
		for (long i = 0; i < overlapping_bodies.size; i++)
		{
			if (overlapping_bodies.data[i] == value)
			{
				found.value = true;
				break;
			}
		}
	}
	if (havok_volume_is_overlap_rejected((long)value, found) == 0 && !found.value)
	{
		overlapping_bodies.append(value);
	}
}
