/* The broad phase finds pairs whose bounding boxes overlap. Before merging additions and
   removals, it puts the smaller object ID first in each pair and sorts both lists by ID.
   The dispatcher skips pairs listed as both added and removed. Only additions pass through
   the filter before the listener for the two kinds is notified. */

#ifndef PHYSLIB_BROADPHASE_PAIRS_H
#define PHYSLIB_BROADPHASE_PAIRS_H

#include "placed_query_shape.h"
#include "pair_island_recorder.h"
#include "physlib_pair_dispatch.h"
#include "physlib_matrix_compare.h"

/* One end of a pair. It is the handle that the broad phase keeps for an object, inside the object's collidable.
   This is an unsigned view of s_physlib_broadphase_record and the first three words of
   s_physlib_broadphase_filter_info. Pair sorting compares object IDs as unsigned. */
struct s_physlib_broadphase_endpoint
{
	unsigned long sweep_box_index;
	unsigned long object_id;  /* Object ID assigned by the world. */
	unsigned long type;  /* Listener table index from 0 to k_physlib_broadphase_kind_count - 1. */
};

/* Orders pairs by the first object ID, then by the second.
   The pair stores both endpoint addresses as longs. */
struct s_physlib_pair_key_order
{
	bool operator()(s_physlib_overlap_pair const &left, s_physlib_overlap_pair const &right) const
	{
		unsigned long left_first_id = ((s_physlib_broadphase_endpoint *)left.first)->object_id;
		unsigned long right_first_id = ((s_physlib_broadphase_endpoint *)right.first)->object_id;
		if (left_first_id < right_first_id) return true;
		if (left_first_id != right_first_id) return false;
		return ((s_physlib_broadphase_endpoint *)left.second)->object_id <
			((s_physlib_broadphase_endpoint *)right.second)->object_id;
	}
};

/* The filter returns true if the dispatcher may report the new pair to its listener.
   Only new pairs go through this filter. The dispatcher passes the two collidables to
   accept through the same virtual entry as c_physlib_pair_filter_interface in
   physlib_overlap_dispatcher.h. The result is a record containing a bool to match the
   original's code. */
class c_physlib_broadphase_pair_filter
{
public:
	virtual s_physlib_bool_result accept(void const *first, void const *second) = 0;
};

#endif
