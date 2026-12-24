// Havok (third-party physics library): what the lists of overlapping pairs from the broad phase are made of,
// the order they are sorted in, and the filter that a new pair must pass.
#ifndef HAVOK_BROADPHASE_PAIRS_H
#define HAVOK_BROADPHASE_PAIRS_H
#include "placed_query_shape.h"
#include "pair_island_recorder.h"
#include "havok_pair_dispatch.h"
#include "havok_matrix_compare.h"

// One end of a pair. It lies 0x10 bytes into the collidable that it stands for. The keys put the pairs in
// order, and the kinds of both ends pick a listener from the dispatcher's table of 8 by 8.
struct s_havok_broadphase_endpoint
{
	unsigned long unknown0;
	unsigned long key;
	unsigned long kind;
};

// Orders pairs by the key of the first end, then by the key of the second.
struct s_havok_pair_key_order
{
	bool operator()(s_havok_stack_pair_entry const &a, s_havok_stack_pair_entry const &b) const
	{
		unsigned long first = ((s_havok_broadphase_endpoint *)a.first)->key;
		unsigned long second = ((s_havok_broadphase_endpoint *)b.first)->key;
		if (first < second) return true;
		if (first != second) return false;
		return ((s_havok_broadphase_endpoint *)a.second)->key < ((s_havok_broadphase_endpoint *)b.second)->key;
	}
};

// Decides whether a new pair may be added. placed_query_shape.h declares the same object, without this
// function, as c_havok_pair_filter_interface. The result is a record and not a plain bool to match the
// original's code.
class c_havok_broadphase_pair_filter
{
public:
	virtual s_havok_matrix_comparison_result accept(void const *first, void const *second) = 0;
};
#endif
