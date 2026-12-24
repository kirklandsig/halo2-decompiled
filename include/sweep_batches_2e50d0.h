#ifndef SWEEP_BATCHES_2E50D0_H
#define SWEEP_BATCHES_2E50D0_H
// Havok (third-party physics library): the three-axis sweep
// (axis_sweep_2e1090.h) adding and taking out many boxes at once, and the
// pass that reports the pairs those boxes start or stop
// (src/havok_sweep_batches.cpp, src/stubs/lane_k1.cpp).
#include "axis_sweep_2e1090.h"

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
	void havok_sweep_report_batch_pairs(s_havok_sweep_endpoint *endpoints, long count, pairs_2e1090 *pairs, s_havok_sweep_pair_change change);
	void havok_sweep_add_box_batch(s_havok_sweep_owner_array const *owners, bounds_array_2e1020 const *bounds, pairs_2e1090 *pairs);
	void havok_sweep_remove_box_batch(s_havok_sweep_owner_array const *owners, pairs_2e1090 *pairs);
};

#endif
