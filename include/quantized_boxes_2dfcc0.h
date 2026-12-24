#ifndef QUANTIZED_BOXES_2DFCC0_H
#define QUANTIZED_BOXES_2DFCC0_H

struct s_havok_sweep_box_slots;

// Moves the boxes' endpoint indices past inserted or removed endpoints.
class c_havok_sweep_index_updater
{
public:
	void havok_sweep_shift_slots_up(s_havok_sweep_box_slots *boxes, long count, unsigned short const *limits);
	void havok_sweep_shift_slots_down(s_havok_sweep_box_slots *boxes, long count, unsigned short const *limits);
};

#endif
