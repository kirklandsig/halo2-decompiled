/* Tells whether a cluster, a region of the level, is the one that belongs to the sky of the current view.
   The objects of a sky lie in a cluster of their own. */

#ifndef CLUSTER_IN_SKY_H
#define CLUSTER_IN_SKY_H

/* Returns true if the cluster belongs to the current view's sky and the sky has a render model.
   Returns false if the cluster index is NONE, the sky is missing or no level structure is loaded. */
bool __fastcall cluster_is_in_current_sky(long cluster_index);

#endif
