/* Sound and AI use the level's clusters to tell how far a sound travels, which doors
   stand in its way and whether it can reach a listener at all. */

#ifndef SOUND_CLUSTER_AUDIBILITY_H
#define SOUND_CLUSTER_AUDIBILITY_H

#include "base_definitions.h"
#include "globals.h"

enum
{
	k_maximum_sound_doors = 128
};

/* The distance between two clusters (sound_cluster_pair_distance) that stands for out of hearing. */
#define k_sound_out_of_reach_distance 256.0f

/* The level's door and distance tables. Each distinct pair of clusters occurs once, in order
   of the lower cluster index and then the higher. A cluster has no entry for itself. */
struct s_structure_audibility
{
	long door_count;
	real distance_lower;  /* World units at distance code 1. */
	real distance_upper;  /* World units at code 254. */
	byte unknown0c[4];
	dword *bits;  /* Two rows of cluster bits per door, one per side. */
	byte unknown14[4];
	dword *door_bits;  /* One row of door bits per cluster. */
	byte unknown1c[4];
	dword *cluster_pair_bits;  /* A set bit means sound cannot pass between the two clusters. */
	byte unknown24[4];
	byte *cluster_pair_distances;  /* 0 means zero distance, 255 means out of hearing. */
	long door_machine_count;
	char *door_machine_indices;  /* Portal reference for each door, or NONE. */
};

/* The part of the loaded structure BSP used for sound. */
struct s_structure_bsp_view
{
	byte unknown00[0x60];
	short *sound_clusters;  /* Portal records start with the back and front cluster indices. */
	byte unknown64[0x9c - 0x64];
	long cluster_count;
	byte unknowna0[0xe8 - 0xa0];
	byte *cluster_pair_values;  /* Packed distance and blocked bit for each pair when audibility_count is zero. */
	byte unknownec[0x220 - 0xec];
	/* A door sound uses the portal on the machine to find the cluster on the listener's side. */
	struct s_structure_cluster_map
	{
		byte unknown00[0xc];
		short *indices;  /* Portal index for each reference. A machine can have several references. */
	} *cluster_map;
	long audibility_count;
	s_structure_audibility *audibility;
};

/* Pass the machine's first portal reference as machine_index. Returns the first matching door,
   or NONE for a missing reference, table or match. */
long sound_find_door_by_machine(s_structure_bsp_view *bsp, long machine_index);

/* Returns side 0 or 1, or NONE if neither side includes the cluster or there is no table. */
long sound_door_get_cluster_side(long cluster_index, s_structure_bsp_view *bsp, long door_index);

/* Tests the pair in the table or the packed byte. A cluster never blocks itself. */
bool sound_cluster_pair_is_blocked(s_structure_bsp_view *bsp, long cluster_a, long cluster_b);

/* Copies the cluster masks for sides 0 and 1. Allow k_maximum_clusters bits each.
   With a table, only the dwords covering cluster_count bits are copied. A missing table clears both full masks. */
void sound_door_get_cluster_masks(s_structure_bsp_view *bsp, dword *bits_a, long door_index, dword *bits_b);

/* Copies this cluster's door bits. A missing table clears k_maximum_sound_doors bits.
   With a table, only the dwords covering door_count bits are copied. No doors leaves the mask untouched. */
void sound_cluster_get_door_mask(s_structure_bsp_view *bsp, dword *bits, long cluster_index);

/* Returns the distance in world units, zero within a cluster. Without a table the low seven bits
   of the packed byte span zero to k_sound_out_of_reach_distance. Test blockage separately. */
real sound_cluster_pair_distance(s_structure_bsp_view *bsp, long cluster_a, long cluster_b);

#endif
