// @flags /O2 /arch:SSE /Gr
/* Fog sampling starts in the point's cluster and follows nearby portals in the loaded structure BSP.
   Clusters appear in discovery order. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <string.h>

#define MAXIMUM_CLUSTERS 512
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

/* Each 0x18-byte result holds a cluster and its distance. This search leaves previous_index at NONE. */
struct s_fog_cluster_distance
{
	long cluster_index;
	real distance;
	byte unknown08[0xc];
	long previous_index;
};

struct s_structure_bsp_planes_view;
struct s_bsp3d_disk;
real structure_portal_distance_to_point(s_structure_bsp_planes_view const *owner, s_bsp3d_disk const *disk, point3f const *point);

/* Follow portals less than 10 world units from the point. Keep the smallest portal distance found for
   each cluster. The starting distance is zero. */
#pragma inline_depth(0)
// @retail 0x12e960
long scenario_fog_clusters_find(long cluster_index, point3f const *point, s_fog_cluster_distance *clusters)
{
	s_fog_structure_bsp *level_section = (s_fog_structure_bsp *)g_loaded_level_section;
	dword visited[MAXIMUM_CLUSTERS / 32];
	short indices[MAXIMUM_CLUSTERS];
	long current = 0;

	memset(visited, 0, sizeof(visited));
	clusters[0].cluster_index = cluster_index;
	clusters[0].distance = 0.0f;
	clusters[0].previous_index = NONE;
	long count = 1;
	indices[cluster_index] = (short)current;
	visited[cluster_index >> 5] |= 1 << (cluster_index & 31);
	do
	{
		s_fog_cluster_distance *entry = &clusters[current];
		current++;
		s_fog_cluster *cluster = &level_section->clusters[entry->cluster_index];

		for (long portal_index = 0; portal_index < cluster->portal_count; portal_index++)
		{
			s_fog_cluster_portal *portal = &level_section->portals[cluster->portal_indices[portal_index]];
			long other = portal->front_cluster;

			if (other == entry->cluster_index)
				other = portal->back_cluster;
			if (other != NONE)
			{
				real distance = structure_portal_distance_to_point((s_structure_bsp_planes_view const *)level_section, (s_bsp3d_disk const *)portal, point);

				if (visited[other >> 5] & (1 << (other & 31)))
				{
					s_fog_cluster_distance *existing = &clusters[indices[other]];

					if (distance > existing->distance)
						distance = existing->distance;
					existing->distance = distance;
				}
				else if (k_fog_cluster_maximum_distance > distance)
				{
					indices[other] = (short)count;
					clusters[count].cluster_index = other;
					clusters[count].distance = distance;
					clusters[count].previous_index = NONE;
					count++;
					visited[other >> 5] |= 1 << (other & 31);
				}
			}
		}
	}
	while (current < count);
	return count;
}
#pragma inline_depth(255)
