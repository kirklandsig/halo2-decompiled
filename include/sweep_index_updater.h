/* Havok keeps the endpoints of collision boxes sorted along each axis during a sweep. */

#ifndef SWEEP_INDEX_UPDATER_H
#define SWEEP_INDEX_UPDATER_H

struct s_havok_sweep_box_slots;

/* Update count boxes in place. The limits array holds the other box's lower and upper
   slots for X in words 4 and 5, Y in 0 and 2, and Z in 1 and 3. */
class c_havok_sweep_index_updater
{
public:
	/* Make room for both endpoints. Limits give their final slots. */
	void havok_sweep_shift_slots_up(s_havok_sweep_box_slots *boxes, long count, unsigned short const *limits);

	/* Close both gaps. Limits give the slots before removal. */
	void havok_sweep_shift_slots_down(s_havok_sweep_box_slots *boxes, long count, unsigned short const *limits);
};

#endif
