/* Permanent decals appear and disappear as level clusters become active or inactive. */

#ifndef CLUSTER_DECALS_H
#define CLUSTER_DECALS_H

/* Removes permanent decal groups whose first decal is in a cluster with level decal placements. */
void __fastcall decals_clear_structure_clusters(void);

/* Places the level's decals in the clusters that have become active and deletes them in those that no
   longer are. The addresses are those of two masks with one bit per cluster. */
void __stdcall decals_update_visible_clusters(long previous_mask_address, long current_mask_address, long cluster_count);

#endif
