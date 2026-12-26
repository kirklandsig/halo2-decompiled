/* How sound carries between the clusters of the level, from tables in the level's structure bsp
   (g_loaded_level_section): which clusters lie on the two sides of a door, which pairs of clusters are cut
   off from each other, and how far sound travels between them. */
#ifndef SOUND_CLUSTER_AUDIBILITY_H
#define SOUND_CLUSTER_AUDIBILITY_H

#include "base_definitions.h"

enum
{
	k_maximum_clusters = 512,
	k_maximum_sound_doors = 128
};

/* The distance between two clusters (sound_cluster_pair_distance) that stands for out of hearing. */
#define k_sound_out_of_reach_distance 256.0f

/* The audibility tables. bits has two rows of cluster bits for each door, one for each side; door_bits has
   a row of door bits for each cluster. cluster_pair_bits marks the pairs of clusters that are cut off from
   each other, and cluster_pair_distances has a byte for each distinct pair (sound_cluster_pair_distance).
   Each door maps to the machine that controls it. */
struct s_structure_audibility
{
	long door_count;
	real distance_lower;
	real distance_upper;
	byte unknown0c[4];
	dword *bits;
	byte unknown14[4];
	dword *door_bits;
	byte unknown1c[4];
	dword *cluster_pair_bits;
	byte unknown24[4];
	byte *cluster_pair_distances;
	long door_machine_count;
	char *door_machine_indices;
};

/* The structure bsp, as the audibility lookups read it. cluster_pair_values is used when there are no
   audibility tables (sound_get_packed_cluster_audibility). */
struct s_structure_bsp_view
{
	byte unknown00[0x60];
	short *sound_clusters;
	byte unknown64[0x9c - 0x64];
	long cluster_count;
	byte unknowna0[0xe8 - 0xa0];
	byte *cluster_pair_values;
	byte unknownec[0x220 - 0xec];
	struct s_structure_cluster_map
	{
		byte unknown00[0xc];
		short *indices;
	} *cluster_map;
	long audibility_count;
	s_structure_audibility *audibility;
};

long sound_find_door_by_machine(s_structure_bsp_view *bsp, long machine_index);
long sound_door_get_cluster_side(long cluster_index, s_structure_bsp_view *bsp, long door_index);
bool sound_cluster_pair_is_blocked(s_structure_bsp_view *bsp, long cluster_a, long cluster_b);
void sound_door_get_cluster_masks(s_structure_bsp_view *bsp, dword *bits_a, long door_index, dword *bits_b);
void sound_cluster_get_door_mask(s_structure_bsp_view *bsp, dword *bits, long cluster_index);
real sound_cluster_pair_distance(s_structure_bsp_view *bsp, long cluster_a, long cluster_b);

#endif
