/* Tells whether a cluster is the one that belongs to the sky of the current view. */

#ifndef CLUSTER_IN_SKY_H
#define CLUSTER_IN_SKY_H

/* Returns false for NONE, a view of kind zero or a missing sky or structure. */
bool __fastcall cluster_is_in_current_sky(long cluster_index);

#endif
