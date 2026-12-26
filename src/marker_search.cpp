// @flags /O2 /Ob1 /arch:SSE /Gr
/* Search the scenario markers in table order. key_a is the marker type. The other keys
   depend on the type. Flag goals use key_b for the base and key_c for the goal number.
   Teleporters use key_c to pair an entrance with an exit. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "marker_search.h"
#include <math.h>
#include "fullscreen_passes.h"
#include "marker_accessors.h"

/* Each key of NONE acts as a wildcard. With a point, a nonnegative radius limits the 3D distance
   and a positive height limits the vertical distance. The search returns the number of indices
   stored, up to maximum_count. */
// @retail 0x19ec40
long marker_find_matching(
	point3f const *point,
	real height,
	short key_a,
	short key_b,
	short key_c,
	long maximum_count,
	long *results,
	real radius)
{
	s_loaded_scenario *scenario = g_scenario;
	real radius_squared = radius * radius;
	/* With one result slot, the first match stays because no squared distance can beat zero. */
	real best_distance_squared = 0.0f;
	long count = 0;

	for (short marker_index = 0; marker_index < scenario->marker_count; marker_index++)
	{
		s_marker_entry *entry = &scenario->marker_entries[marker_index];

		if (key_a == NONE || key_a == entry->key_a)
		{
			if (key_b == NONE || key_b == entry->key_b)
			{
				if (key_c == NONE || key_c == entry->key_c)
				{
					real distance_squared = 0.0f;

					if (point)
					{
						point3f position;
						marker_get_position_and_angle(marker_index, &position, NULL);
						distance_squared = distance_sq3f(&position, point);
						if (radius >= 0.0f && distance_squared > radius_squared)
							continue;
						if (height > 0.0f && fabs(entry->position.z - point->z) > height)
							continue;
					}

					if (count < maximum_count)
						results[count++] = marker_index;
					else if (count == 1 && best_distance_squared > distance_squared)
					{
						results[0] = marker_index;
						best_distance_squared = distance_squared;
					}
				}
			}
		}
	}

	return count;
}
