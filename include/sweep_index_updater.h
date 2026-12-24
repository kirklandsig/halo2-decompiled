// Keeps the slots of the boxes, which are the places of their endpoints in the sorted lists of the sweep,
// right when another box is added or removed.

#ifndef SWEEP_INDEX_UPDATER_H
#define SWEEP_INDEX_UPDATER_H

struct s_havok_sweep_box_slots;

// Moves the slots of count boxes one step for each limit they pass: up when endpoints are inserted, down when
// they are taken out. limits are the slots of the other box, the lower and the upper one of an axis: words 4
// and 5 for x, 0 and 2 for y, 1 and 3 for z.
class c_havok_sweep_index_updater
{
public:
	void havok_sweep_shift_slots_up(s_havok_sweep_box_slots *boxes, long count, unsigned short const *limits);
	void havok_sweep_shift_slots_down(s_havok_sweep_box_slots *boxes, long count, unsigned short const *limits);
};

#endif
