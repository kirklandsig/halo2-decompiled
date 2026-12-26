/* Tells whether a cluster is the one that belongs to the sky of the current view. */

#ifndef CLUSTER_IN_SKY_H
#define CLUSTER_IN_SKY_H

/* Returns true if the cluster belongs to the sky of the current view. Returns false for NONE, a missing sky or
   structure, or a sky without a render model. */
bool __fastcall cluster_is_in_current_sky(long cluster_index);

#endif
