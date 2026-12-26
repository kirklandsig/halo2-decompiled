/* Batch operations update the three sweep axes together and report the overlaps that begin or end. */

#ifndef HAVOK_SWEEP_BATCHES_H
#define HAVOK_SWEEP_BATCHES_H

#include "havok_axis_sweep.h"

/* Each owner points to the current sweep index of its box. */
struct s_havok_sweep_owner_array
{
	long **data;
	long size;
	long capacity_and_flags;
};

/* The batch adds a box to each overlapping grid cell on entry (1) and removes it on exit (0). */
struct s_havok_sweep_pair_change
{
	char starting;

	s_havok_sweep_pair_change(char value) : starting(value) {}
};

/* The sweep edits all three endpoint lists before it reports new overlaps. */
class c_havok_sweep_batches : public c_havok_axis_sweep
{
public:
	/* Sorts count box indices by lower x slot, appends owner pairs and updates grid membership.
	   Each endpoint holds a slot in value and a box index in id. */
	void havok_sweep_report_batch_pairs(s_havok_sweep_endpoint *endpoints, long count,
		s_havok_sweep_pair_array *pairs, s_havok_sweep_pair_change change);

	/* Inserts one box per owner in bounds order and writes its index back to the owner.
	   An empty bounds array leaves the sweep alone. */
	void havok_sweep_add_box_batch(s_havok_sweep_owner_array const *owners, s_havok_aabbs const *bounds,
		s_havok_sweep_pair_array *pairs);

	/* Appends lost overlaps before clearing the removed indices and renumbering boxes that fill the gaps. */
	void havok_sweep_remove_box_batch(s_havok_sweep_owner_array const *owners, s_havok_sweep_pair_array *pairs);
};

#endif
