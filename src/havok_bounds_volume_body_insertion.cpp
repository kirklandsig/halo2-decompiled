// @flags /O2 /GL-
// Havok (third-party physics library): adds a value to an object's list,
// unless a listener objects or (when asked to check) it is there already.
#include "havok_bounds_volume.h"

// Checks for duplicates when requested and adds the body if the overlap listeners allow it.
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
