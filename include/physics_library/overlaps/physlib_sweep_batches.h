/* Batch operations update the three sweep axes together and report the overlaps that begin or end. */

#ifndef PHYSLIB_SWEEP_BATCHES_H
#define PHYSLIB_SWEEP_BATCHES_H

#include "physlib_axis_sweep.h"

/* The slots of the endpoints to remove from one axis. The caller passes an s_physlib_sweep_index_stack, and
   this record names its first two fields. s_physlib_box_renumbering reads the start of another such stack. */
struct s_physlib_removed_slots
{
	unsigned short *indices;
	long count;
};

/* Each surviving box's old index selects its new position after compaction. */
struct s_physlib_box_renumbering
{
	unsigned short *new_index;
};

/* Edits one sorted endpoint list. axis is 0 for x, 1 for y and 2 for z.
   physlib_sweep_axis_merge_runs requires two adjacent sorted runs in data, first_count old endpoints
   followed by second_count new ones.
   physlib_sweep_axis_remove_slots requires at least one slot. The caller has already moved the boxes.
   It closes the gaps and updates the box indices of the surviving endpoints.
   Both operations record changed slots in the boxes and take the array of s_physlib_sweep_box as bytes.
   This view of s_physlib_sweep_axis reads the capacity as an unsigned word. */
class c_physlib_sweep_axis_editor
{
public:
	s_physlib_sweep_endpoint *data;
	long size;
	unsigned long capacity_and_flags;

	void physlib_sweep_axis_merge_runs(char *boxes, long first_count, long second_count, long axis);
	void physlib_sweep_axis_remove_slots(char *boxes, s_physlib_removed_slots *removed,
		long axis, s_physlib_box_renumbering const *renumbering);
};

/* Each owner points to the current sweep index of its box. */
struct s_physlib_sweep_owner_array
{
	long **data;
	long size;
	long capacity_and_flags;
};

/* Tells whether the reported overlaps begin (1) or end (0). Only grid cells need to know. The batch adds
   a box to each overlapping grid cell on entry (1) and removes it on exit (0). */
struct s_physlib_sweep_pair_change
{
	char starting;

	s_physlib_sweep_pair_change(char value) : starting(value) {}
};

/* The operations of the sweep on a whole batch of boxes. insert_boxes and remove_boxes of
   c_physlib_axis_sweep call them. Adding edits all three endpoint lists before it reports new overlaps.
   Removing reports the lost overlaps before it edits the lists. */
class c_physlib_sweep_batches : public c_physlib_axis_sweep
{
public:
	/* Appends each overlapping pair involving the batch once, even if both boxes belong to the batch.
	   Sorts the count entries of batch in place. Each holds the lower x slot in value and the box index in id.
	   Overlaps with grid cells change their membership lists without producing pairs. */
	void physlib_sweep_report_batch_pairs(s_physlib_sweep_endpoint *batch, long count,
		s_physlib_sweep_pair_array *pairs, s_physlib_sweep_pair_change change);

	/* Inserts one box per owner in bounds order and writes its index back to the owner.
	   An empty bounds array leaves the sweep alone. */
	void physlib_sweep_add_box_batch(s_physlib_sweep_owner_array const *owners, s_physlib_aabbs const *bounds,
		s_physlib_sweep_pair_array *pairs);

	/* Removes a batch of boxes and appends the lost overlaps. The caller supplies at least one owner.
	   Sets each removed owner's index to zero and renumbers the boxes moved from the end to fill the gaps. */
	void physlib_sweep_remove_box_batch(s_physlib_sweep_owner_array const *owners, s_physlib_sweep_pair_array *pairs);
};

#endif
