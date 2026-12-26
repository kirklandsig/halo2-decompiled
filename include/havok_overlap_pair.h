/* The pairs of addresses that the islands and the world queue. */

#ifndef HAVOK_OVERLAP_PAIR_H
#define HAVOK_OVERLAP_PAIR_H

/* The island queues the same two endpoint addresses that the broad phase copies to its stack. */
struct s_havok_overlap_pair
{
	long first;
	long second;
};

/* Each request stores two body pointers so the world can find their current islands at merge time. */
struct s_havok_pending_island_merge
{
	long first;
	long second;
};

#endif
