// @flags /O2 /Ob1 /arch:SSE /Gr
/* The game rules and teleporters search the scenario's markers in table order.
   Flag goals have a base and a goal number. Teleporters pair an entrance and exit by marker number. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "marker_search.h"
#include <math.h>
#include "vector_magnitudes.h"
#include "marker_accessors.h"

/* Finds scenario markers by type, team and number and returns the count of indices stored, up to maximum_count.
   NONE accepts any value for that key. With a point, a nonnegative radius limits the 3D distance
   and a positive height limits the vertical distance. */
// @retail 0x19ec40
long marker_find_matching(
	point3f const *point,
	real height,
	short marker_type,
	short team_designator,
	short marker_number,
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

		if (marker_type == NONE || marker_type == entry->marker_type)
		{
			if (team_designator == NONE || team_designator == entry->team_designator)
			{
				if (marker_number == NONE || marker_number == entry->marker_number)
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
