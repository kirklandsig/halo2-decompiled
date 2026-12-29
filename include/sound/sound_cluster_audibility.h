/* Sound and AI use the level's clusters (regions joined by portals) to tell how far a sound travels,
   which doors stand in its way and whether it can reach a listener at all. */

#ifndef SOUND_CLUSTER_AUDIBILITY_H
#define SOUND_CLUSTER_AUDIBILITY_H

#include "base_definitions.h"
#include "globals.h"
#include "structure_cluster_portals.h"

enum
{
	k_maximum_sound_doors = 128
};

/* The distance between two clusters (sound_cluster_pair_distance) that stands for out of hearing. */
#define k_sound_out_of_reach_distance 256.0f

/* Lower bound on a path length or range used as a divisor. */
#define k_minimum_sound_path_distance 0.001f

/* The level's door and distance tables. Each distinct pair of clusters occurs once, in order
   of the lower cluster index and then the higher. A cluster has no entry for itself. */
struct s_structure_audibility
{
	long door_count;
	real distance_lower;  /* World units at distance code 1. */
	real distance_upper;  /* World units at code 254. */
	byte unknown0c[4];
	dword *door_side_cluster_bits;  /* Two rows of cluster bits per door, one per side. */
	byte unknown14[4];
	dword *door_bits;  /* One row of door bits per cluster. */
	byte unknown1c[4];
	dword *cluster_pair_bits;  /* A set bit means sound cannot pass between the two clusters. */
	byte unknown24[4];
	byte *cluster_pair_distances;  /* 0 means zero distance, 255 means out of hearing. */
	long door_portal_reference_count;
	char *door_portal_references;  /* Portal reference for each door, or NONE. */
};

/* Returns the first index in door_portal_references that matches first_portal_reference, or NONE for
   a missing reference, table or match. The reference starts the machine's range of portal indices
   in bsp->portal_references->portal_indices. */
long sound_find_door_by_portal_reference(s_structure_bsp_tag *bsp, long first_portal_reference);

/* Returns on which side of a door a cluster lies, 0 or 1, or NONE if neither side includes it or there
   is no table. */
long sound_door_get_cluster_side(long cluster_index, s_structure_bsp_tag *bsp, long door_index);

/* Returns true if sound cannot pass between two clusters. A cluster never blocks itself.
   Without an audibility table, the top bit of the pair's byte in bsp->cluster_pair_values marks
   the pair as blocked. The low seven bits encode the distance. */
bool sound_cluster_pair_is_blocked(s_structure_bsp_tag *bsp, long cluster_a, long cluster_b);

/* Copies the masks of the clusters on sides 0 and 1 of a door. Each output needs room for k_maximum_clusters
   bits. With a table, only the dwords covering cluster_count bits are copied. A missing table clears both full
   masks. */
void sound_door_get_cluster_masks(s_structure_bsp_tag *bsp, dword *side_0_bits, long door_index, dword *side_1_bits);

/* Copies the mask of the doors that affect sound in a cluster. A missing table clears k_maximum_sound_doors bits.
   With a table, only the dwords covering door_count bits are copied. No doors leaves the mask untouched. */
void sound_cluster_get_door_mask(s_structure_bsp_tag *bsp, dword *bits, long cluster_index);

/* Returns how far sound travels between two clusters in world units, zero within a cluster. Without a table the
   low seven bits of the packed byte span zero to k_sound_out_of_reach_distance. Test blockage separately. */
real sound_cluster_pair_distance(s_structure_bsp_tag *bsp, long cluster_a, long cluster_b);

#endif
