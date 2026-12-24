// @flags /O2 /Ob1 /arch:SSE /Gr
/* SOUND_CLUSTER_AUDIBILITY.CPP: lookups in the structure bsp's audibility data.
   Decompiled by lane F: 0x18c3b0 calls them with register arguments. */

#include "base_definitions.h"
#include <string.h>
#include "sound_cluster_audibility.h"

// Finds the audibility table entry for a door machine index or returns -1.
// @retail 0x249e20
long sound_find_door_by_machine(s_structure_bsp_view *bsp, long index)
{
	long result = NONE;

	if (index != NONE && bsp->audibility_count > 0)
	{
		s_structure_audibility *audibility = bsp->audibility;
		for (long i = 0; i < audibility->cluster_count; i++)
		{
			if (audibility->clusters[i] == index)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Returns which side of a door contains the listener cluster or -1 if neither side lists it.
// @retail 0x249e60
long sound_door_get_cluster_side(long cluster_index, s_structure_bsp_view *bsp, long index)
{
	long result = NONE;

	if (bsp->audibility_count > 0)
	{
		s_structure_audibility *audibility = bsp->audibility;
		long row = 2 * index;
		dword *bits = audibility->bits;
		long stride = (bsp->cluster_count + 31) >> 5;

		if (bits[stride * row + (cluster_index >> 5)] & (1 << (cluster_index & 0x1f)))
		{
			result = 0;
		}
		else if (audibility->bits[stride * (row + 1) + (cluster_index >> 5)] & (1 << (cluster_index & 0x1f)))
		{
			result = 1;
		}
	}
	return result;
}

/* ---- lane O: the values kept for each pair of clusters ---- */

/* the index of the pair (a, b), a < b, in a triangular table of n clusters */
static inline long cluster_pair_index(long a, long b, long n)
{
	return (n - 1) * a - (a + 1) * a / 2 + b - 1;
}

static inline long cluster_minimum(long a, long b)
{
	long result = b;

	if (a <= b)
		result = a;
	return result;
}

static inline long cluster_maximum(long a, long b)
{
	long result = b;

	if (a > b)
		result = a;
	return result;
}

/* the byte the bsp keeps for a pair of clusters (bit 7: audible, the rest
   a distance) */
// @retail 0x249ed0
byte sound_get_packed_cluster_audibility(short cluster_a, short cluster_b, s_structure_bsp_view *bsp)
{
	if (cluster_a != cluster_b)
	{
		if (cluster_a > cluster_b)
		{
			short swap = cluster_a;

			cluster_a = cluster_b;
			cluster_b = swap;
		}
		return bsp->cluster_pair_values[(bsp->cluster_count - 1) * cluster_a - (cluster_a + 1) * cluster_a / 2 + cluster_b - 1];
	}

	return 0;
}

/* true when sound carries between two clusters */
// @retail 0x249c20
bool sound_cluster_pair_is_blocked(s_structure_bsp_view *bsp, long cluster_a, long cluster_b)
{
	bool result = false;

	if (cluster_a != cluster_b)
	{
		if (bsp->audibility_count > 0)
		{
			dword *bits = bsp->audibility->cluster_pair_bits;
			long low = cluster_minimum(cluster_a, cluster_b);
			long high = cluster_maximum(cluster_a, cluster_b);
			long index = cluster_pair_index(low, high, bsp->cluster_count);

			result = (bits[index >> 5] & (1 << (index & 0x1f))) != 0;
		}
		else
		{
			result = sound_get_packed_cluster_audibility((short)cluster_a, (short)cluster_b, bsp) >> 7;
		}
	}
	return result;
}

/* the two rows of cluster bits of an index (512 bits each at most) */
// @retail 0x249c90
void sound_door_get_cluster_masks(s_structure_bsp_view *bsp, dword *bits_a, long index, dword *bits_b)
{
	if (bsp->audibility_count > 0)
	{
		s_structure_audibility *audibility = bsp->audibility;
		long row = 2 * index;
		long count = (bsp->cluster_count + 31) >> 5;
		dword *source_b = audibility->bits + count * (row + 1);
		dword *source_a = audibility->bits + count * row;

		memcpy(bits_a, source_a, count * sizeof(dword));
		memcpy(bits_b, source_b, ((bsp->cluster_count + 31) >> 5) * sizeof(dword));
	}
	else
	{
		memset(bits_a, 0, 0x40);
		memset(bits_b, 0, 0x40);
	}
}

/* the row of door bits of an index (128 bits at most) */
// @retail 0x249d10
void sound_cluster_get_door_mask(s_structure_bsp_view *bsp, dword *bits, long index)
{
	if (bsp->audibility_count > 0)
	{
		s_structure_audibility *audibility = bsp->audibility;

		if (audibility->door_count > 0)
		{
			long count = (audibility->door_count + 31) >> 5;

			memcpy(bits, audibility->door_bits + count * index, count * sizeof(dword));
		}
	}
	else
	{
		memset(bits, 0, 0x10);
	}
}

/* the distance sound travels between two clusters */
// The default is a ternary on the same test as the branch below: VC then loads both
// constants before the branch, as retail does, and threads the repeated test.
// @retail 0x249d60
real sound_cluster_pair_distance(s_structure_bsp_view *bsp, long cluster_a, long cluster_b)
{
	real local_0 = cluster_a != cluster_b ? 255.0f : 0.0f;
	if (cluster_a != cluster_b)
	{
		if (bsp->audibility_count > 0)
		{
			s_structure_audibility *audibility = bsp->audibility;
			long low = cluster_minimum(cluster_a, cluster_b);
			long high = cluster_maximum(cluster_a, cluster_b);
			byte value = audibility->cluster_pair_distances[cluster_pair_index(low, high, bsp->cluster_count)];
			if (value == 0)
				local_0 = 0.0f;
			else if (value == 0xff)
				local_0 = 256.0f;
			else
			{
				real local_1 = audibility->distance_lower;
				real local_2 = audibility->distance_upper;
				local_0 = (real)(value - 1) * (1.0f / 253.0f);
				local_2 -= local_1;
				local_0 *= local_2;
				local_0 += local_1;
			}
		}
		else
			local_0 = (real)(sound_get_packed_cluster_audibility((short)cluster_a, (short)cluster_b, bsp) & ~0x80) * (256.0f / 127.0f);
	}
	return local_0;
}
