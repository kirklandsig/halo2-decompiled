// @flags /O2 /arch:SSE /Gr
/* Two steps in the making of a decal: it is copied to every cluster it reaches into, and the texture
   coordinates and the brightness of each of its vertices are packed into 32 bits. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <math.h>
#include "decal_cluster_spread.h"
#include "structure_cluster_portals.h"
#include "decal_records.h"
#include "collision_result.h"

#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

/* rounds down to a whole number */
static __forceinline long float_to_int_down(real value)
{
	__asm
	{
		movss xmm0, value
		cvttss2si eax, xmm0
		cvtsi2ss xmm1, eax
		cmpneqss xmm1, xmm0
		cmpltss xmm0, g_math_real_zero
		andps xmm0, xmm1
		movmskps ecx, xmm0
		sub eax, ecx
	}
}

#include "cluster_marks_storage.h"

// Chains a copy of the decal into each other cluster that the sphere reaches from its place, as long as there are
// records.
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
			count = structure_flood_from_sphere(placement->end_location.cluster_index, &placement->point, radius, k_decal_cluster_limit, clusters);
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
		else
		{
			count = 1;
			clusters[0] = placement->end_location.cluster_index;
		}
	}

	if (count > k_decal_cluster_limit)
		count = k_decal_cluster_limit;

	long cluster_count = count;
	s_decal_datum *last = (s_decal_datum *)g_decals->data + (decal_index & 0xffff);
	for (long i = 0; i < cluster_count; i++)
	{
		long cluster_index = clusters[i];
		if (cluster_index != placement->end_location.cluster_index)
		{
			long next = decal_copy_to_cluster(cluster_index, decal_index);
			if (next == NONE)
			{
				break;
			}
			last->next_in_group_index = next;
			last = (s_decal_datum *)g_decals->data + (next & 0xffff);
		}
	}
}

// Packs a vector into 32 bits: i in the lowest 11, j in the next 11 and k in the upper 10. Each component is
// limited to -1 to 1 and stored as a signed number, rounded down.
// @retail 0x180c60
dword vector3d_pack(vector3f const *vector)
{
	long i = float_to_int_down(PIN(vector->i, -1.0f, 1.0f) * 1023.5f) & 0x7ff;
	long j = float_to_int_down(PIN(vector->j, -1.0f, 1.0f) * 1023.5f) & 0x7ff;
	long k = float_to_int_down(PIN(vector->k, -1.0f, 1.0f) * 511.5f);

	return (((k << 11) | j) << 11) | i;
}
