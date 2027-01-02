/* The permanent decals of the level, marks on its surfaces that the map places. They appear and disappear as their
   clusters, the parts that a level is divided into, become visible or leave the view. */

#ifndef CLUSTER_DECALS_H
#define CLUSTER_DECALS_H

/* Removes permanent decal groups whose first decal is in a cluster with level decal placements.
   A group is a decal with its copies in other clusters. */
void __fastcall decals_clear_structure_clusters(void);

/* Places level decals as their clusters come into view. On leaving view, those clusters lose
   permanent groups whose first decal is there. Both masks have one bit per cluster. */
void __stdcall decals_update_visible_clusters(long previous_mask_address, long current_mask_address, long cluster_count);

#endif
