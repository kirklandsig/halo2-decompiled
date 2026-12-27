/* Shifts the sorted endpoint slots of collision boxes when a box is inserted or removed. Havok, the
   physics library, keeps box endpoints sorted along each axis during a sweep. */

#ifndef SWEEP_INDEX_UPDATER_H
#define SWEEP_INDEX_UPDATER_H

struct s_havok_sweep_box_slots;

/* Adjust the endpoint slots of count boxes in place, preserving their owners. On insertion count
   excludes the new box. On removal it still includes the departing box. Its lower and upper slots
   are in limits at words 4 and 5 for X, 0 and 2 for Y, and 1 and 3 for Z. */
class c_havok_sweep_index_updater
{
public:
	/* Make room for both endpoints. Limits give their final slots. */
	void havok_sweep_shift_slots_up(s_havok_sweep_box_slots *boxes, long count, unsigned short const *limits);

	/* Close both gaps. Limits give the slots before removal. */
	void havok_sweep_shift_slots_down(s_havok_sweep_box_slots *boxes, long count, unsigned short const *limits);
};

#endif
