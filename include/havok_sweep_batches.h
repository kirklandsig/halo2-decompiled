// Batch operations update the three sweep axes together and report the overlaps that begin or end.

#ifndef HAVOK_SWEEP_BATCHES_H
#define HAVOK_SWEEP_BATCHES_H
#include "havok_axis_sweep.h"

// Each owner points to the current sweep index of its box.
struct s_havok_sweep_owner_array
{
	long **data;
	long size;
	long capacity_and_flags;
};

// A value of 1 starts overlaps and 0 ends them. The sweep passes this flag by value.
struct s_havok_sweep_pair_change
{
	char starting;

	s_havok_sweep_pair_change(char value) : starting(value) {}
};

class c_havok_sweep_batches : public c_havok_axis_sweep
{
public:
	// Each entry pairs a box index with the slot of its lower x endpoint.
	void havok_sweep_report_batch_pairs(s_havok_sweep_endpoint *endpoints, long count, s_havok_sweep_pair_array *pairs, s_havok_sweep_pair_change change);
	void havok_sweep_add_box_batch(s_havok_sweep_owner_array const *owners, s_havok_aabbs const *bounds, s_havok_sweep_pair_array *pairs);
	void havok_sweep_remove_box_batch(s_havok_sweep_owner_array const *owners, s_havok_sweep_pair_array *pairs);
};

#endif
