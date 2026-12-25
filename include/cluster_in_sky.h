/* Tells whether a cluster is the one that belongs to the sky of the current view. */

#ifndef CLUSTER_IN_SKY_H
#define CLUSTER_IN_SKY_H

/* Tells whether the cluster holds the things in the sky of the current view. A view of kind 0 has no sky. */
bool __fastcall cluster_is_in_current_sky(long cluster_index);

#endif
