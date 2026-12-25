/* Iterating over the clusters occupied by an object. */

#ifndef OBJECT_CLUSTER_WALK_H
#define OBJECT_CLUSTER_WALK_H

struct s_object_link_iterator;

/* Starts a walk over the clusters of an object's topmost parent and returns the first cluster, or NONE.
   Only the topmost parent is entered in the clusters, in one of two partitions: objects that collide
   and the others. */
short __fastcall object_cluster_walk_begin(long object_index, s_object_link_iterator *iterator);

#endif
