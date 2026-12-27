/* Tells whether a cluster, a region of the level, is the one that belongs to the sky of the current view.
   The objects of a sky lie in a cluster of their own. */

#ifndef CLUSTER_IN_SKY_H
#define CLUSTER_IN_SKY_H

/* Returns true if the cluster belongs to the sky of the current view. Returns false for NONE, a missing sky or
   loaded level structure, or a sky without a render model. */
bool __fastcall cluster_is_in_current_sky(long cluster_index);

#endif
