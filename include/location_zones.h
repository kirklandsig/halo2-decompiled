/* Structure clusters refer to zones that determine whether a point is submerged.
   Actors, effects and location_point_is_submerged share this test. */

#ifndef LOCATION_ZONES_H
#define LOCATION_ZONES_H

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "structure_geometry.h"
#include "structure_location.h"

struct s_location_zone_bsp
{
	byte unknown00[0x68];
	s_bsp_fog_plane *fog_planes;
	byte unknown6c[0xa0 - 0x6c];
	s_level_cluster *clusters;
	byte unknowna4[0xd4 - 0xa4];
	long sound_count;
	byte *sounds;
};

/* Tells whether a point lies in the plane fog of its cluster (s_level_cluster::fog_reference), as water is one. The fog
   counts only if its plane has a material, which zone_index receives if requested. */
__forceinline bool location_point_in_zone_inline(s_location const *location, point3f const *point, short *zone_index)
{
	bool result = false;
	short cluster_index = location->cluster_index;

	if (cluster_index != NONE)
	{
		s_level_cluster *cluster = &((s_location_zone_bsp *)g_loaded_level_section)->clusters[cluster_index];

		if (cluster->fog_reference != NONE)
		{
			s_bsp_fog_plane *entry = &((s_location_zone_bsp *)g_loaded_level_section)->fog_planes[cluster->fog_reference & k_fog_reference_index_mask];
			plane3f const *plane = &entry->plane;

			if (entry->material_type != NONE)
			{
				if (!(cluster->fog_reference & k_fog_reference_plane_flag) || 0.0f > plane->k * point->z + plane->j * point->y + plane->i * point->x - plane->d)
				{
					result = true;
					if (zone_index)
						*zone_index = entry->material_type;
				}
			}
		}
	}
	return result;
}

#endif
