// @flags /O2 /GL-
// Havok (third-party physics library): adds a value to an object's list,
// unless a listener objects or (when asked to check) it is there already.
#include "contact_query_bounds_30b480.h"

// @retail 0x30b2a0
void c_contact_query_bounds_volume::function_30b2a0(value_30b2a0 *value, bool check)
{
	flag_30af20 found;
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
	if (function_30af20((long)value, found) == 0 && !found.value)
	{
		values.append(value);
	}
}
