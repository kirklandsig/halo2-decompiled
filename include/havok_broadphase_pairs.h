/* The broad phase puts the smaller object ID first in each pair and sorts both lists by ID.
   The dispatcher skips pairs listed as both added and removed. Only additions pass through
   the filter before the listener for the two kinds is notified. */

#ifndef HAVOK_BROADPHASE_PAIRS_H
#define HAVOK_BROADPHASE_PAIRS_H

#include "placed_query_shape.h"
#include "pair_island_recorder.h"
#include "havok_pair_dispatch.h"
#include "havok_matrix_compare.h"

/* The world object keeps this handle immediately after its collision body. */
struct s_havok_broadphase_endpoint
{
	unsigned long sweep_box_index;
	unsigned long key;  /* Object ID assigned by the world. */
	unsigned long kind;  /* Listener table index from 0 to k_havok_broadphase_kind_count - 1. */
};

/* Orders pairs by the key of the first end, then by the key of the second. */
struct s_havok_pair_key_order
{
	bool operator()(s_havok_stack_pair_entry const &left, s_havok_stack_pair_entry const &right) const
	{
		unsigned long first = ((s_havok_broadphase_endpoint *)left.first)->key;
		unsigned long second = ((s_havok_broadphase_endpoint *)right.first)->key;
		if (first < second) return true;
		if (first != second) return false;
		return ((s_havok_broadphase_endpoint *)left.second)->key <
			((s_havok_broadphase_endpoint *)right.second)->key;
	}
};

/* Only new pairs go through this filter. The dispatcher passes the two collidables through slot_0
   of c_havok_pair_filter_interface in placed_query_shape.h. The filter returns a record containing
   a bool to match the original's code. */
class c_havok_broadphase_pair_filter
{
public:
	virtual s_havok_bool_result accept(void const *first, void const *second) = 0;
};

#endif
