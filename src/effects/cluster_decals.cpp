// @flags /O2 /arch:SSE /Gr
/* The permanent decals (marks on surfaces) that a level places on its own structure. Each cluster, a region
   of the level, has a range of them, and they exist only while the cluster is visible. Start at
   decals_update_visible_clusters, which places and deletes them as the view changes. */

#include "base_definitions.h"
#include "globals.h"
#include "vector_angles.h"
#include "tag_links.h"
#include "cluster_decals.h"
#include "decal_records.h"
#include "decal_placement.h"
#include "structure_geometry.h"
#include "bit_vector.h"

// The angles are signed bytes. The value 127 is half a turn in yaw and a quarter turn in pitch.
#define k_decal_yaw_radians_per_step 0.02473695f
#define k_decal_pitch_radians_per_step 0.012368475f
#define k_level_decal_radius_scale 1.0f
#define k_level_decal_deterministic 1 /* makes the decal permanent and takes its random choices from its position */

// Removes permanent decal groups whose first decal is in a cluster with level decal placements.
// A group is a decal with its copies in other clusters.
// @retail 0x23aa70
void decals_clear_structure_clusters(void)
{
	s_structure_bsp_tag *structure = g_loaded_level_section;

	if (structure->decal_count)
	{
		for (short i = 0; i < structure->cluster_count; i++)
		{
			s_level_cluster *cluster = &structure->clusters[i];

			if (cluster->first_decal != NONE && cluster->decal_count > 0)
			{
				decals_delete_permanent_in_cluster(i);
			}
		}
	}
}

/* A decal that the level places. Yaw and pitch give the direction from the position toward the surface. */
struct s_cluster_decal_placement
{
	point3f position;
	byte palette_index; /* its tag in the scenario's decal_palette */
	byte unknown0d;
	char yaw;
	char pitch;
};
CHECK_SIZE(s_cluster_decal_placement, 0x10);

/* Nonzero if the cluster's bit is set in a mask with one bit per cluster. */
#define CLUSTER_MASK_TEST(mask, index) \
	((mask)[(index) >> k_bit_vector_dword_shift] & (1 << ((index) & k_bit_vector_dword_mask)))

/* Places the level's decals in the clusters that have become visible and deletes them in those that no longer
   are. The addresses are those of two masks with one bit per cluster. */
// @retail 0x23aad0
void __stdcall decals_update_visible_clusters(long previous_mask_address, long current_mask_address, long cluster_count)
{
	s_structure_bsp_tag *structure = g_loaded_level_section;
	if (structure->decal_count)
	{
		for (short i = 0; i < cluster_count; i++)
		{
			s_level_cluster *cluster = &structure->clusters[i];
			if (cluster->first_decal != NONE && cluster->decal_count > 0)
			{
				dword const *previous_mask = (dword const *)previous_mask_address;
				dword const *current_mask = (dword const *)current_mask_address;
				if (CLUSTER_MASK_TEST(previous_mask, i) && !CLUSTER_MASK_TEST(current_mask, i))
				{
					decals_delete_permanent_in_cluster(i);
				}
				else if (!CLUSTER_MASK_TEST(previous_mask, i) && CLUSTER_MASK_TEST(current_mask, i))
				{
					for (long j = 0; j < cluster->decal_count; j++)
					{
						s_cluster_decal_placement *entry = &structure->decals[cluster->first_decal + j];
						long tag_index = g_scenario->decal_palette[entry->palette_index].tag_index;
						real yaw = entry->yaw * k_decal_yaw_radians_per_step;
						real pitch = entry->pitch * k_decal_pitch_radians_per_step;
						vector3f direction;
						direction_from_angles(&direction, yaw, pitch);
						// The decal looks the same on every visit, because its position seeds its random choices.
						// NONE leaves the choice of the sequence to them.
						decal_place_at_point(&entry->position, NULL, tag_index, &direction,
							k_level_decal_radius_scale, k_level_decal_deterministic, NONE, 0);
					}
				}
			}
		}
	}
}
