#ifndef HAVOK_SWEEP_BATCHES_H
#define HAVOK_SWEEP_BATCHES_H
// Havok (third-party physics library): the three-axis sweep
// (havok_axis_sweep.h) adding and taking out many boxes at once, and the
// pass that reports the pairs those boxes start or stop
// (src/havok_sweep_batches.cpp, src/stubs/lane_k1.cpp).
#include "havok_axis_sweep.h"

// a list of owners, each pointing at the word that holds its box's index
struct s_havok_sweep_owner_array
{
	long **data;
	long size;
	long capacity_and_flags;
};

// whether the pairs the boxes take part in start (1) or stop (0), passed by
// value
struct s_havok_sweep_pair_change
{
	char starting;

	s_havok_sweep_pair_change(char value) : starting(value) {}
};

class c_havok_sweep_batches : public c_havok_axis_sweep
{
public:
	// each box's lower x endpoint (its index and value) against the sweep:
	// the pairs they make, reported to `pairs`
	void havok_sweep_report_batch_pairs(s_havok_sweep_endpoint *endpoints, long count, s_havok_pairs *pairs, s_havok_sweep_pair_change change);
	void havok_sweep_add_box_batch(s_havok_sweep_owner_array const *owners, s_havok_aabbs const *bounds, s_havok_pairs *pairs);
	void havok_sweep_remove_box_batch(s_havok_sweep_owner_array const *owners, s_havok_pairs *pairs);
};

#endif
