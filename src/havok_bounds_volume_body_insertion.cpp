// @flags /O2 /GL-
// Havok (third-party physics library): adds a body to the list of bodies found in a box volume of the physics
// world.
#include "havok_bounds_volume.h"

// Adds the body unless a listener rejects it or, when check is set, it is in the list already. The listeners
// are asked in both cases and are told whether the body was found in the list.
// @retail 0x30b2a0
void c_contact_query_bounds_volume::havok_bounds_volume_add_body(s_havok_bounds_volume_body *value, bool check)
{
	s_havok_prior_overlap_flag found;
	found.value = false;
	if (check)
	{
		for (long i = 0; i < values.size; i++)
		{
			if (values.data[i] == value)
			{
				found.value = true;
				break;
			}
		}
	}
	if (havok_volume_is_overlap_rejected((long)value, found) == 0 && !found.value)
	{
		values.append(value);
	}
}
