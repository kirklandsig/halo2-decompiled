/* The permanent decals of the level, marks on its surfaces that the map places. They appear and disappear as their
   clusters, the parts that a level is divided into, become visible or leave the view. */

#ifndef CLUSTER_DECALS_H
#define CLUSTER_DECALS_H

/* Removes permanent decal groups whose first decal is in a cluster with level decal placements.
   A group is a decal with its copies in other clusters. */
void __fastcall decals_clear_structure_clusters(void);

/* Places the level's decals in the clusters that have become visible and deletes them in those that no
   longer are. The addresses are those of two visibility masks with one bit per cluster. */
void __stdcall decals_update_visible_clusters(long previous_mask_address, long current_mask_address, long cluster_count);

#endif
