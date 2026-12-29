/* Pairs of addresses for overlapping bodies and pending island merges.
   An island is a group of bodies simulated together. The broad phase finds bodies whose bounding boxes overlap. */

#ifndef PHYSLIB_OVERLAP_PAIR_H
#define PHYSLIB_OVERLAP_PAIR_H

/* Two broad-phase handle addresses (endpoints) for an overlapping pair.
   Each is the address of the handle inside a collidable, an s_physlib_broadphase_endpoint in
   physlib_broadphase_pairs.h.
   A sweep collects its pairs in stack arrays of this record. An island queues its waiting pairs in the same form. */
struct s_physlib_overlap_pair
{
	long first;
	long second;
};

/* A queued request to merge two islands. Each request stores two body pointers so the world can find their current
   islands at merge time. */
struct s_physlib_pending_island_merge
{
	long first;
	long second;
};

#endif
