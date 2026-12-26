/* Iterating over the clusters occupied by an object. */

#ifndef OBJECT_CLUSTER_WALK_H
#define OBJECT_CLUSTER_WALK_H

struct s_cluster_partition;

// The index points to the next link, or NONE at the end.
struct s_object_link_iterator
{
	s_cluster_partition const *owner;
	long index;
};

/* Requires a live object index. Returns the first cluster of the topmost parent, or NONE if it has none.
   Only that parent is registered, in the colliding or noncolliding partition. Continue with
   object_cluster_walk_advance in object_transforms.h. */
short __fastcall object_cluster_walk_begin(long object_index, s_object_link_iterator *iterator);

#endif
