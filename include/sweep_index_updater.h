// Keeps each box endpoint's index in its axis's sorted list up to date as boxes enter or leave the sweep.

#ifndef SWEEP_INDEX_UPDATER_H
#define SWEEP_INDEX_UPDATER_H

struct s_havok_sweep_box_slots;

// Each endpoint shifts one slot for each insertion or removal before it on the same axis.
// The limits array gives the other box's lower and upper slots in words 4 and 5 for x,
// 0 and 2 for y, and 1 and 3 for z. Insertion limits are the slots after both insertions.
class c_havok_sweep_index_updater
{
public:
	void havok_sweep_shift_slots_up(s_havok_sweep_box_slots *boxes, long count, unsigned short const *limits);
	void havok_sweep_shift_slots_down(s_havok_sweep_box_slots *boxes, long count, unsigned short const *limits);
};

#endif
