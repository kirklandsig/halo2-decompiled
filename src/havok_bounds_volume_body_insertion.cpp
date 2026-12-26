// @flags /O2 /GL-
// Havok (third-party physics library): adds a body to the list of bodies found in a box volume of the physics
// world.
#include "havok_bounds_volume.h"

// Adds a body to the volume's overlap list unless the listeners reject it or the optional check finds a duplicate.
// Listeners run from last to first and can change the initial answer, which rejects only detected duplicates.
// Without the check, listeners receive a false membership flag even for a duplicate.
// @retail 0x30b2a0
void c_contact_query_bounds_volume::havok_bounds_volume_add_body(s_havok_bounds_volume_body *body, bool check_duplicates)
{
	s_havok_prior_overlap_flag found;
	found.value = false;
	if (check_duplicates)
	{
		for (long i = 0; i < overlapping_bodies.size; i++)
		{
			if (overlapping_bodies.data[i] == body)
			{
				found.value = true;
				break;
			}
		}
	}
	if (havok_volume_is_overlap_rejected((long)body, found) == 0 && !found.value)
	{
		overlapping_bodies.append(body);
	}
}
