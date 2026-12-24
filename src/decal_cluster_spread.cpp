// @flags /O2 /arch:SSE /Gr
/* Two steps in the making of a decal: it is copied to every cluster it reaches into, and the texture
   coordinates and the brightness of each of its vertices are packed into 32 bits. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <math.h>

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

/* the place of a decal, from the collision that made it */
struct s_cluster_query
{
	byte unknown00[8];
	point3f point;
	byte unknown14[0xc];
	short cluster_index;
};

/* the end of a decal's record in g_decals: next is the copy of the same decal in another cluster */
struct s_cluster_reference
{
	byte unknown00[0x3c];
	long next;
};

#include "cluster_marks_storage.h"

short __stdcall structure_flood_from_sphere(short cluster_index, point3f const *point, real radius, short maximum_count, short *clusters);
long __stdcall decal_copy_to_cluster(long cluster_index, long datum_index);

// The portal search lists up to 512 clusters including the starting cluster. Chains a copy of the decal
// into each other cluster reached by the sphere, stopping when no more records are available.
// @retail 0x180b60
void __stdcall decal_spread_to_clusters(s_cluster_query const *query, real radius_squared, long datum_index)
{
	short clusters[0x200];
	real radius = (real)sqrt(radius_squared);
	short count = 0;

	if (query->cluster_index != NONE)
	{
		if (radius > 0.0f)
		{
			g_cluster_marks_storage.current_cluster_stamp++;
			g_cluster_marks_storage.is_cluster_walk_active = true;
			count = structure_flood_from_sphere(query->cluster_index, &query->point, radius, 0x200, clusters);
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
		else
		{
			count = 1;
			clusters[0] = query->cluster_index;
		}
	}

	if (count > 0x200)
		count = 0x200;

	long cluster_count = count;
	s_cluster_reference *reference = (s_cluster_reference *)g_decals->data + (datum_index & 0xffff);
	for (long i = 0; i < cluster_count; i++)
	{
		long cluster_index = clusters[i];
		if (cluster_index != query->cluster_index)
		{
			long next = decal_copy_to_cluster(cluster_index, datum_index);
			if (next == NONE)
			{
				break;
			}
			reference->next = next;
			reference = (s_cluster_reference *)g_decals->data + (next & 0xffff);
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
