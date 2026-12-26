/* Structure clusters refer to zones that determine whether a point is submerged.
   Actors, effects and location_point_is_submerged share this test. */

#ifndef LOCATION_ZONES_H
#define LOCATION_ZONES_H

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "structure_geometry.h"
#include "structure_location.h"

struct s_loop_path_sound;

/* The loaded structure supplies cluster fog planes and background sounds for location queries. */
struct s_location_zone_bsp
{
	byte unknown00[0x5c];
	long portal_count;
	s_structure_portal *portals;
	byte unknown64[4];
	s_bsp_fog_plane *fog_planes;
	byte unknown6c[0xa0 - 0x6c];
	s_level_cluster *clusters;
	byte unknowna4[0xd4 - 0xa4];
	long sound_count;
	s_loop_path_sound *sounds;  /* Background sound entries indexed by s_level_cluster::sound_index. */
};

CHECK_OFFSET(s_location_zone_bsp, portal_count, 0x5c);
CHECK_OFFSET(s_location_zone_bsp, portals, 0x60);
CHECK_OFFSET(s_location_zone_bsp, sounds, 0xd8);

/* Requires a cluster with a fog reference and a material. A plane divides the cluster only when its flag is
   set, in which case the point must lie strictly below it. On success, writes the material if requested. */
__forceinline bool location_point_in_zone_inline(s_location const *location, point3f const *point, short *material_type)
{
	bool result = false;
	short cluster_index = location->cluster_index;

	if (cluster_index != NONE)
	{
		s_level_cluster *cluster = &((s_location_zone_bsp *)g_loaded_level_section)->clusters[cluster_index];

		if (cluster->fog_reference != NONE)
		{
			s_bsp_fog_plane *entry = &((s_location_zone_bsp *)g_loaded_level_section)->fog_planes[
				cluster->fog_reference & k_fog_reference_index_mask];
			plane3f const *plane = &entry->plane;

			if (entry->material_type != NONE)
			{
				if (!(cluster->fog_reference & k_fog_reference_plane_flag) ||
					0.0f > plane->k * point->z + plane->j * point->y +
						plane->i * point->x - plane->d)
				{
					result = true;
					if (material_type)
						*material_type = entry->material_type;
				}
			}
		}
	}
	return result;
}

#endif
