/* Shifts the endpoint slots of collision boxes when a box is inserted or removed. The sweep of the physics library
   finds overlapping boxes (c_physlib_axis_sweep). It keeps the box endpoints of each axis in a sorted list. A slot is
   the place of an endpoint in that list. */

#ifndef SWEEP_INDEX_UPDATER_H
#define SWEEP_INDEX_UPDATER_H

struct s_physlib_sweep_box_slots;

/* Adjusts the endpoint slots of count boxes in place. The owner field of each box record stays as it is.
   On insertion count excludes the new box. On removal it still includes the departing box. limits holds the
   lower and upper slots of the new or departing box, in the order of the _physlib_sweep_slot_ names in
   physlib_axis_sweep.h: words 4 and 5 for X, 0 and 2 for Y, and 1 and 3 for Z.
   The class has no fields. The sweep calls it through a cast of its own address. */
class c_physlib_sweep_index_updater
{
public:
	/* Makes room for the two endpoints of a new box. limits gives their final slots. */
	void physlib_sweep_shift_slots_up(s_physlib_sweep_box_slots *boxes, long count, unsigned short const *limits);

	/* Closes the two gaps that a departing box leaves. limits gives its slots before the removal. */
	void physlib_sweep_shift_slots_down(s_physlib_sweep_box_slots *boxes, long count, unsigned short const *limits);
};

#endif
