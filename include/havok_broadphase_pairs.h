#ifndef HAVOK_BROADPHASE_PAIRS_H
#define HAVOK_BROADPHASE_PAIRS_H
#include "placed_query_shape.h"
#include "pair_island_recorder.h"
#include "havok_pair_dispatch.h"
#include "havok_matrix_compare.h"

// A pair points at handles inside their owners. Their unsigned keys order
// the pairs; their kinds select one of the dispatcher's 8-by-8 handlers.
struct s_havok_broadphase_endpoint
{
	unsigned long unknown0;
	unsigned long key;
	unsigned long kind;
};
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
// The listener prefix used by this call has a hidden-pointer bool result.
// Older game views keep that interface opaque; do not change their layout.
class c_havok_broadphase_pair_filter
{
public:
	virtual s_havok_matrix_comparison_result accept(void const *first, void const *second) = 0;
};
#endif
