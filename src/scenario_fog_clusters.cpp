// @flags /O2 /arch:SSE /Gr
/* Fog sampling starts in the point's cluster and follows nearby portals in the loaded structure BSP.
   Clusters appear in discovery order. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <string.h>
#include "scenario_fog_clusters.h"
#include "structure_cluster_portals.h"

enum
{
	k_maximum_clusters = 512
};

#define k_fog_cluster_maximum_distance 10.0f

/* Each 0x24-byte portal connects the clusters on either side of its plane. */
struct s_fog_cluster_portal
{
	short front_cluster;
	short back_cluster;
	long plane_index;
	point3f center;
	real radius;
	byte unknown18[0xc];
};

/* Each 0xb0-byte cluster lists its portals by index. */
struct s_fog_cluster
{
	byte unknown00[0x8c];
	long portal_count;
	short *portal_indices;
	byte unknown94[0xb0 - 0x94];
};

struct s_fog_structure_bsp
{
	byte unknown00[0x60];
	s_fog_cluster_portal *portals;
	byte unknown64[0xa0 - 0x64];
	s_fog_cluster *clusters;
};

struct s_structure_bsp_planes_view;

/* Follow portals less than 10 world units from the point. Keep the smallest portal distance found for
   each cluster. The starting distance is zero. */
#pragma inline_depth(0)
// @retail 0x12e960
long scenario_fog_clusters_find(long cluster_index, point3f const *point, s_fog_cluster_distance *clusters)
{
	s_fog_structure_bsp *level_section = (s_fog_structure_bsp *)g_loaded_level_section;
	dword visited[k_game_cluster_mask_words];
	short cluster_result_indices[k_maximum_clusters];
	long current_index = 0;

	memset(visited, 0, sizeof(visited));
	clusters[0].cluster_index = cluster_index;
	clusters[0].distance = 0.0f;
	clusters[0].ramped_entry_index = NONE;
	long count = 1;
	cluster_result_indices[cluster_index] = (short)current_index;
	visited[cluster_index >> 5] |= 1 << (cluster_index & 31);
	do
	{
		s_fog_cluster_distance *entry = &clusters[current_index];
		current_index++;
		s_fog_cluster *cluster = &level_section->clusters[entry->cluster_index];

		for (long portal_index = 0; portal_index < cluster->portal_count; portal_index++)
		{
			s_fog_cluster_portal *portal = &level_section->portals[cluster->portal_indices[portal_index]];
			long other_cluster_index = portal->front_cluster;

			if (other_cluster_index == entry->cluster_index)
				other_cluster_index = portal->back_cluster;
			if (other_cluster_index != NONE)
			{
				real distance = structure_portal_distance_to_point((s_structure_bsp_planes_view const *)level_section, (s_bsp3d_disk const *)portal, point);

				if (visited[other_cluster_index >> 5] & (1 << (other_cluster_index & 31)))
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
					visited[other_cluster_index >> 5] |= 1 << (other_cluster_index & 31);
				}
			}
		}
	}
	while (current_index < count);
	return count;
}
#pragma inline_depth(255)
