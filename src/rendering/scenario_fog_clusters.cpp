// @flags /O2 /arch:SSE /Gr
/* Finds the clusters whose fog can show at a point. The loaded section of the level (structure BSP) is
   divided into clusters, joined by openings called portals. The search starts in the point's cluster and
   follows the nearby portals. Clusters appear in discovery order. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <string.h>
#include "scenario_fog_clusters.h"
#include "structure_cluster_portals.h"
#include "structure_geometry.h"
#include "ai_clumps.h"

#define k_fog_cluster_maximum_distance 10.0f

/* Lists the clusters near a point with their distances and returns their count. Each portal is treated
   as a disk, and the search follows those less than 10 world units from the point. Each cluster keeps
   the shortest distance from the point to a portal leading into it. The starting cluster keeps distance
   zero. The pragma keeps the call to structure_portal_distance_to_point, as in the original. */
#pragma inline_depth(0)
// @retail 0x12e960
long scenario_fog_clusters_find(long cluster_index, point3f const *point, s_fog_cluster_distance *clusters)
{
	s_structure_bsp_tag *level_section = g_loaded_level_section;
	dword visited[k_game_cluster_mask_words];
	short cluster_result_indices[k_maximum_clusters];
	long current_index = 0;

	memset(visited, 0, sizeof(visited));
	clusters[0].cluster_index = cluster_index;
	clusters[0].distance = 0.0f;
	clusters[0].ramped_entry_index = NONE;
	long count = 1;
	cluster_result_indices[cluster_index] = (short)current_index;
	visited[cluster_index >> (long)k_cluster_word_shift] |= 1 << (cluster_index & (long)k_cluster_bit_mask);

	// The results double as a queue. Newly discovered clusters go at the end.
	do
	{
		s_fog_cluster_distance *entry = &clusters[current_index];
		current_index++;
		s_level_cluster *cluster = &level_section->clusters[entry->cluster_index];

		for (long portal_index = 0; portal_index < cluster->portal_count; portal_index++)
		{
			s_structure_portal *portal = &level_section->portals[cluster->portal_indices[portal_index]];
			long other_cluster_index = portal->back_cluster_index;

			if (other_cluster_index == entry->cluster_index)
				other_cluster_index = portal->front_cluster_index;
			if (other_cluster_index != NONE)
			{
				real distance = structure_portal_distance_to_point((s_structure_bsp_tag const *)level_section, portal, point);

				if (visited[other_cluster_index >> (long)k_cluster_word_shift] &
					(1 << (other_cluster_index & (long)k_cluster_bit_mask)))
				{
					s_fog_cluster_distance *existing_entry = &clusters[cluster_result_indices[other_cluster_index]];

					if (distance > existing_entry->distance)
						distance = existing_entry->distance;
					existing_entry->distance = distance;
				}
				else if (k_fog_cluster_maximum_distance > distance)
				{
					cluster_result_indices[other_cluster_index] = (short)count;
					clusters[count].cluster_index = other_cluster_index;
					clusters[count].distance = distance;
					clusters[count].ramped_entry_index = NONE;
					count++;
					visited[other_cluster_index >> (long)k_cluster_word_shift] |=
						1 << (other_cluster_index & (long)k_cluster_bit_mask);
				}
			}
		}
	}
	while (current_index < count);
	return count;
}
#pragma inline_depth(255)
