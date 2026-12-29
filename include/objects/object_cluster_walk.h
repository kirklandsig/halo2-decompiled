/* Visits the clusters occupied by an object. Clusters are regions of the map joined by portals. */

#ifndef OBJECT_CLUSTER_WALK_H
#define OBJECT_CLUSTER_WALK_H

struct s_cluster_partition;

// The index points to the next link, or NONE at the end.
struct s_object_link_iterator
{
	s_cluster_partition const *owner;
	long index;
};

/* Starts a walk over the clusters of the object's topmost parent and returns the first cluster,
   or NONE if there are none. The caller must supply a live object index. Only the topmost parent
   is registered, in the colliding or noncolliding partition. Continue with object_cluster_walk_advance
   in object_transforms.h. */
short __fastcall object_cluster_walk_begin(long object_index, s_object_link_iterator *iterator);

#endif
