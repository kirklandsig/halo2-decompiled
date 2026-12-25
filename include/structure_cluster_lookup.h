/* Two lookups in the loaded structure bsp, the level's geometry, which is divided into clusters: the
   cluster that a leaf belongs to, and whether one cluster can be seen from another. */

#ifndef STRUCTURE_CLUSTER_LOOKUP_H
#define STRUCTURE_CLUSTER_LOOKUP_H

/* Returns the cluster of a leaf, or NONE if the leaf is NONE. */
long __fastcall structure_leaf_cluster_get(long leaf_index);

#endif
