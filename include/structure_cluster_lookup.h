/* Look up the cluster containing a leaf of the loaded level. */

#ifndef STRUCTURE_CLUSTER_LOOKUP_H
#define STRUCTURE_CLUSTER_LOOKUP_H

/* Returns the cluster of a leaf, or NONE if the leaf is NONE. */
long __fastcall structure_leaf_cluster_get(long leaf_index);

#endif
