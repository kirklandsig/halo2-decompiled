/* Structure clusters refer to zones that determine whether a point is submerged.
   Actors, effects and location_point_is_submerged share this test. */

#ifndef LOCATION_ZONES_H
#define LOCATION_ZONES_H

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"

struct s_location_zone_cluster
{
	byte unknown00[0x70];
	signed char zone;
	byte unknown71;
	short entry_index;
	byte unknown74[0xb0 - 0x74];
};

struct s_location_zone
{
	byte unknown00[2];
	short index;
	plane3f plane;
	byte unknown14[4];
};

struct s_location_zone_bsp
{
	byte unknown00[0x68];
	s_location_zone *zones;
	byte unknown6c[0xa0 - 0x6c];
	s_location_zone_cluster *clusters;
	byte unknowna4[0xd4 - 0xa4];
	long entry_count;
	byte *entries;
};

/* Apart from NONE, the low seven bits select the zone. A clear high bit includes the whole
   cluster. A set high bit includes only points strictly below the plane.
   On success, zone_index receives the zone's material index if requested. */
__forceinline bool location_point_in_zone_inline(s_location const *location, point3f const *point, short *zone_index)
{
	bool result = false;
	short cluster_index = location->cluster_index;

	if (cluster_index != NONE)
	{
		s_location_zone_cluster *cluster = &((s_location_zone_bsp *)g_loaded_level_section)->clusters[cluster_index];

		if (cluster->zone != NONE)
		{
			s_location_zone *entry = &((s_location_zone_bsp *)g_loaded_level_section)->zones[cluster->zone & 0x7f];
			plane3f const *plane = &entry->plane;

			if (entry->index != NONE)
			{
				if (!(cluster->zone & 0x80) || 0.0f > plane->k * point->z + plane->j * point->y + plane->i * point->x - plane->d)
				{
					result = true;
					if (zone_index)
						*zone_index = entry->index;
				}
			}
		}
	}
	return result;
}

#endif
