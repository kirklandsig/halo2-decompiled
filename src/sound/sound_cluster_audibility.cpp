// @flags /O2 /Ob1 /arch:SSE /Gr
// Lookups in the level's audibility tables for the sound system and AI. They tell how far sound travels
// between clusters (regions of the level joined by portals), whether it can pass between them and which
// clusters lie on each side of a door.

#include "base_definitions.h"
#include "bit_vector.h"
#include <string.h>
#include "sound_cluster_audibility.h"

enum
{
	k_sides_per_door = 2,
	_packed_cluster_blocked_bit = 7,
	k_packed_cluster_blocked_flag = 1 << _packed_cluster_blocked_bit,
	k_cluster_distance_out_of_reach = 0xff
};

#define k_packed_distance_maximum 127.0f
#define k_cluster_distance_intervals 253.0f
#define k_initial_cluster_distance 255.0f

// Returns the first matching door index in the audibility table, or NONE. A door is a machine that opens and closes
// portals. Its first portal reference is the start of its range in s_machine_portal_references::portal_indices.
// @retail 0x249e20
long sound_find_door_by_portal_reference(s_structure_bsp_tag *bsp, long first_portal_reference)
{
	long result = NONE;

	if (first_portal_reference != NONE && bsp->audibility_count > 0)
	{
		s_structure_audibility *audibility = bsp->audibility;
		for (long i = 0; i < audibility->door_portal_reference_count; i++)
		{
			if (audibility->door_portal_references[i] == first_portal_reference)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Returns on which side of a door a cluster lies, 0 or 1, or NONE if it is on neither.
// @retail 0x249e60
long sound_door_get_cluster_side(long cluster_index, s_structure_bsp_tag *bsp, long door_index)
{
	long result = NONE;

	if (bsp->audibility_count > 0)
	{
		s_structure_audibility *audibility = bsp->audibility;
		long row = k_sides_per_door * door_index;
		dword *bits = audibility->door_side_cluster_bits;
		long stride = (bsp->cluster_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift;

		if (bits[stride * row + (cluster_index >> k_bit_vector_dword_shift)] & (1 << (cluster_index & k_bit_vector_dword_mask)))
		{
			result = 0;
		}
		else if (audibility->door_side_cluster_bits[stride * (row + 1) + (cluster_index >> k_bit_vector_dword_shift)] & (1 << (cluster_index & k_bit_vector_dword_mask)))
		{
			result = 1;
		}
	}
	return result;
}

// Returns the place of a pair of clusters in the pair tables. low must be the smaller index of two different
// clusters. The tables hold each pair once, in rows of decreasing length, and no cluster paired with itself.
static inline long cluster_pair_index(long low, long high, long cluster_count)
{
	return (cluster_count - 1) * low - (low + 1) * low / 2 + high - 1;
}

static inline long cluster_minimum(long first, long second)
{
	long result = second;

	if (first <= second)
		result = first;
	return result;
}

static inline long cluster_maximum(long first, long second)
{
	long result = second;

	if (first > second)
		result = first;
	return result;
}

/* Returns the packed audibility byte for a pair of clusters in a BSP (a loaded section of the level) without
   audibility tables. The top bit marks a blocked pair. The remaining bits give distance on a scale from zero to
   k_sound_out_of_reach_distance. A cluster paired with itself gives zero. */
// @retail 0x249ed0
byte sound_get_packed_cluster_audibility(short cluster_a, short cluster_b, s_structure_bsp_tag *bsp)
{
	if (cluster_a != cluster_b)
	{
		if (cluster_a > cluster_b)
		{
			short swap = cluster_a;

			cluster_a = cluster_b;
			cluster_b = swap;
		}
		// Use the same triangular layout as cluster_pair_index, keeping the indices short here.
		return bsp->cluster_pair_values[(bsp->cluster_count - 1) * cluster_a -
			(cluster_a + 1) * cluster_a / 2 + cluster_b - 1];
	}

	return 0;
}

/* Tells whether sound is blocked between two clusters. Without an audibility table it tests the top bit
   of the pair's packed byte. */
// @retail 0x249c20
bool sound_cluster_pair_is_blocked(s_structure_bsp_tag *bsp, long cluster_a, long cluster_b)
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

			result = (bits[index >> k_bit_vector_dword_shift] & (1 << (index & k_bit_vector_dword_mask))) != 0;
		}
		else
		{
			result = sound_get_packed_cluster_audibility((short)cluster_a, (short)cluster_b, bsp) >>
				(long)_packed_cluster_blocked_bit;
		}
	}
	return result;
}

// Copies the masks of the clusters on the two sides of a door. Each output needs room for k_maximum_clusters bits.
// A missing table clears both full masks. Otherwise only the words covering this level's clusters are copied.
// @retail 0x249c90
void sound_door_get_cluster_masks(s_structure_bsp_tag *bsp, dword *side_0_bits, long door_index, dword *side_1_bits)
{
	if (bsp->audibility_count > 0)
	{
		s_structure_audibility *audibility = bsp->audibility;
		long row = k_sides_per_door * door_index;
		long count = (bsp->cluster_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift;
		dword *side_1_row = audibility->door_side_cluster_bits + count * (row + 1);
		dword *side_0_row = audibility->door_side_cluster_bits + count * row;

		memcpy(side_0_bits, side_0_row, count * sizeof(dword));
		memcpy(side_1_bits, side_1_row, ((bsp->cluster_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * sizeof(dword));
	}
	else
	{
		memset(side_0_bits, 0, k_maximum_clusters / 8);
		memset(side_1_bits, 0, k_maximum_clusters / 8);
	}
}

// Copies the mask of the doors that affect sound in a cluster into a buffer with room for k_maximum_sound_doors bits.
// A missing table clears the full mask. A table with no doors leaves it untouched.
// Otherwise only the words covering this level's doors are copied.
// @retail 0x249d10
void sound_cluster_get_door_mask(s_structure_bsp_tag *bsp, dword *bits, long cluster_index)
{
	if (bsp->audibility_count > 0)
	{
		s_structure_audibility *audibility = bsp->audibility;

		if (audibility->door_count > 0)
		{
			long count = (audibility->door_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift;

			memcpy(bits, audibility->door_bits + count * cluster_index, count * sizeof(dword));
		}
	}
	else
	{
		memset(bits, 0, k_maximum_sound_doors / 8);
	}
}

/* Returns the distance sound travels between two clusters in world units, or zero within a cluster.
   In the audibility table, code 0 means zero distance and 255 means out of hearing.
   Codes 1 through 254 divide the range from distance_lower to distance_upper into 253 equal steps.
   Without an audibility table it uses the packed distance independently of the blocked bit.
   The cluster indices are compared twice to match the original's code. */
// @retail 0x249d60
real sound_cluster_pair_distance(s_structure_bsp_tag *bsp, long cluster_a, long cluster_b)
{
	real distance = cluster_a != cluster_b ? k_initial_cluster_distance : 0.0f;
	if (cluster_a != cluster_b)
	{
		if (bsp->audibility_count > 0)
		{
			s_structure_audibility *audibility = bsp->audibility;
			long low = cluster_minimum(cluster_a, cluster_b);
			long high = cluster_maximum(cluster_a, cluster_b);
			byte encoded_distance = audibility->cluster_pair_distances[cluster_pair_index(low, high, bsp->cluster_count)];
			if (encoded_distance == 0)
				distance = 0.0f;
			else if (encoded_distance == k_cluster_distance_out_of_reach)
				distance = k_sound_out_of_reach_distance;
			else
			{
				real lower = audibility->distance_lower;
				real range = audibility->distance_upper;
				distance = (real)(encoded_distance - 1) * (1.0f / k_cluster_distance_intervals);
				range -= lower;
				distance *= range;
				distance += lower;
			}
		}
		else
			distance = (real)(sound_get_packed_cluster_audibility((short)cluster_a, (short)cluster_b, bsp) &
				~k_packed_cluster_blocked_flag) * (k_sound_out_of_reach_distance / k_packed_distance_maximum);
	}
	return distance;
}
