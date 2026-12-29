/* Looks up the cluster containing a leaf of the loaded level. The level's BSP tree divides space into
   leaves grouped into clusters, which are regions of the level. */

#ifndef STRUCTURE_CLUSTER_LOOKUP_H
#define STRUCTURE_CLUSTER_LOOKUP_H

/* Returns the cluster of a leaf, or NONE if the leaf is NONE. */
long __fastcall structure_leaf_cluster_get(long leaf_index);

#endif
