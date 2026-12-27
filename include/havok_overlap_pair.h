/* Pairs of addresses for overlapping bodies and pending island merges.
   An island is a group of bodies simulated together. The broad phase finds bodies whose bounding boxes overlap. */

#ifndef HAVOK_OVERLAP_PAIR_H
#define HAVOK_OVERLAP_PAIR_H

/* Two broad-phase handle addresses (endpoints) for an overlapping pair.
   The island queues the same two endpoint addresses that the broad phase copies to its stack. */
struct s_havok_overlap_pair
{
	long first;
	long second;
};

/* A queued request to merge two islands. Each request stores two body pointers so the world can find their current
   islands at merge time. */
struct s_havok_pending_island_merge
{
	long first;
	long second;
};

#endif
