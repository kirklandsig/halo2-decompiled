/* Actors and effects use the cluster's fog to test whether a point is submerged.
   Effects use this test to distinguish above water from underwater.
   location_point_is_submerged calls the same test. */

#ifndef LOCATION_ZONES_H
#define LOCATION_ZONES_H

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "structure_geometry.h"
#include "structure_location.h"

/* Returns whether the point is submerged. Without a cluster, a fog reference or a material it is not.
   If the reference has the plane flag, the point must lie strictly below the plane. Without the flag the whole
   cluster is submerged. On success, writes the material if requested.
   This test always reads the material from fog_planes. Without the flag, collision_point_is_inside_solid
   uses the same index in g_scenario->planar_fogs. */
__forceinline bool location_point_in_zone_inline(s_location const *location, point3f const *point, short *material_type)
{
	bool result = false;
	short cluster_index = location->cluster_index;

	if (cluster_index != NONE)
	{
		s_level_cluster *cluster = &g_loaded_level_section->clusters[cluster_index];

		if (cluster->fog_reference != NONE)
		{
			s_bsp_fog_plane *entry = &g_loaded_level_section->fog_planes[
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
