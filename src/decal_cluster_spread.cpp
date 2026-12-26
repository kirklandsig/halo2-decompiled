// @flags /O2 /arch:SSE /Gr
/* Two steps in the making of a decal: it is copied to other clusters its bounding sphere reaches, and the texture
   coordinates and the brightness of each of its vertices are packed into 32 bits. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <math.h>
#include "decal_cluster_spread.h"
#include "structure_cluster_portals.h"
#include "decal_records.h"
#include "collision_result.h"
#include "cluster_marks_storage.h"
#include "floor_to_long.h"

#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

#define k_packed_vector_xy_scale 1023.5f
#define k_packed_vector_z_scale 511.5f
#define k_packed_vector_xy_mask 0x7ff
#define k_packed_vector_xy_bits 11

// The first decal already covers the hit cluster. Link a record for each other cluster reached
// through the portals until the pool fills. All copies share the first decal's vertex block.
// @retail 0x180b60
void __stdcall decal_spread_to_clusters(s_collision_test_result const *placement, real radius_squared, long decal_index)
{
	short clusters[k_decal_cluster_limit];
	real radius = (real)sqrt(radius_squared);
	short count = 0;

	if (placement->end_location.cluster_index != NONE)
	{
		if (radius > 0.0f)
		{
			g_cluster_marks_storage.current_cluster_stamp++;
			g_cluster_marks_storage.is_cluster_walk_active = true;
			count = structure_flood_from_sphere(placement->end_location.cluster_index,
				&placement->point, radius, k_decal_cluster_limit, clusters);
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
		else
		{
			count = 1;
			clusters[0] = placement->end_location.cluster_index;
		}
	}

	// The flood returns the number reached, which can exceed the number written.
	if (count > k_decal_cluster_limit)
		count = k_decal_cluster_limit;

	long cluster_count = count;
	s_decal_datum *last = (s_decal_datum *)g_decals->data + (decal_index & k_record_pool_index_mask);
	for (long i = 0; i < cluster_count; i++)
	{
		long cluster_index = clusters[i];
		if (cluster_index != placement->end_location.cluster_index)
		{
			long copy_index = decal_copy_to_cluster(cluster_index, decal_index);
			if (copy_index == NONE)
			{
				break;
			}
			last->next_in_group_index = copy_index;
			last = (s_decal_datum *)g_decals->data + (copy_index & k_record_pool_index_mask);
		}
	}
}

// Packs a vector into 32 bits: i in the lowest 11, j in the next 11 and k in the upper 10. Each component is
// limited to -1 to 1 and stored as a signed number, rounded down.
// @retail 0x180c60
dword vector3d_pack(vector3f const *vector)
{
	long i = floor_to_long_inline(PIN(vector->i, -1.0f, 1.0f) * k_packed_vector_xy_scale) & k_packed_vector_xy_mask;
	long j = floor_to_long_inline(PIN(vector->j, -1.0f, 1.0f) * k_packed_vector_xy_scale) & k_packed_vector_xy_mask;
	long k = floor_to_long_inline(PIN(vector->k, -1.0f, 1.0f) * k_packed_vector_z_scale);

	return (((k << k_packed_vector_xy_bits) | j) << k_packed_vector_xy_bits) | i;
}
