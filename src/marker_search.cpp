// @flags /O2 /Ob1 /arch:SSE /Gr
/* The search scans the marker table in g_scenario in order. Each marker has three 16-bit keys
   that identify it to the game rules. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "marker_search.h"
#include <math.h>

real distance_sq3f(point3f const *a, point3f const *b);
void marker_get_position_and_angle(long index, point3f *position, real *angle);

/* Each key of -1 acts as a wildcard. With a point, a nonnegative radius limits the 3D distance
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
	s_palette_source_globals *globals = g_scenario;
	real radius_squared = radius * radius;
	/* With one result slot, the first match stays because no squared distance can beat zero. */
	real best = 0.0f;
	long count = 0;

	for (short i = 0; i < globals->marker_count; i++)
	{
		s_marker_entry *entry = &globals->marker_entries[i];

		if (key_a == -1 || key_a == entry->key_a)
		{
			if (key_b == -1 || key_b == entry->key_b)
			{
				if (key_c == -1 || key_c == entry->key_c)
				{
					real distance_squared = 0.0f;

					if (point)
					{
						point3f position;
						marker_get_position_and_angle(i, &position, NULL);
						distance_squared = distance_sq3f(&position, point);
						if (radius >= 0.0f && distance_squared > radius_squared)
							continue;
						if (height > 0.0f && fabs(entry->position.z - point->z) > height)
							continue;
					}

					if (count < maximum_count)
						results[count++] = i;
					else if (count == 1 && best > distance_squared)
					{
						results[0] = i;
						best = distance_squared;
					}
				}
			}
		}
	}

	return count;
}
