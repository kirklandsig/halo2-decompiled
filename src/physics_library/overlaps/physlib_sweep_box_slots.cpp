// @flags /O2 /GL-
// Updates the endpoint slots stored in boxes when the sweep inserts or removes one box.
// The update excludes the new box on insertion and includes the departing box on removal.
// A slot is an endpoint's position in the sorted list of its axis.
// Inserting or removing a box can shift each remaining endpoint by up to two slots.
// Each true comparison contributes -1 to a slot's change. Insertion subtracts the sum and removal adds it.
#include <mmintrin.h>
#include "physlib_axis_sweep.h"

enum
{
	k_physlib_sweep_keep_x_change = 0xffff,
	k_physlib_sweep_discard_owner_change = 0
};

// The first four words hold lower y, lower z, upper y and upper z. The second half holds both
// x slots followed by the owner. In both loops, 0xffff keeps the changes in the two x lanes.
// Zero clears the changes in the two owner lanes, so the owner stays intact.
struct __declspec(align(16)) s_physlib_sweep_box_slots
{
	unsigned short words[8];

	__m64 &yz_slots() { return *(__m64 *)&words[0]; }
	__m64 &x_and_owner() { return *(__m64 *)&words[4]; }
};

#include "sweep_index_updater.h"

// Moves each slot up once for every new endpoint inserted before it on the same axis.
// The limits are the final insertion slots. The upper slot already includes the shift from
// inserting the lower endpoint, so its comparison uses the limit minus two instead of minus one.
// @retail 0x2dfcc0
void c_physlib_sweep_index_updater::physlib_sweep_shift_slots_up(s_physlib_sweep_box_slots *boxes, long count, unsigned short const *limits)
{
	s_physlib_sweep_box_slots lower, upper;
	__declspec(align(16)) __m64 mask;
	lower.words[5] = lower.words[4] = limits[_physlib_sweep_slot_lower_x] - 1;
	lower.words[2] = lower.words[0] = limits[_physlib_sweep_slot_lower_y] - 1;
	lower.words[3] = lower.words[1] = limits[_physlib_sweep_slot_lower_z] - 1;
	upper.words[5] = upper.words[4] = limits[_physlib_sweep_slot_upper_x] - 2;
	unsigned short upper_y;
	upper_y = limits[_physlib_sweep_slot_upper_y] - 2;
	upper.words[0] = upper_y;
	upper.words[1] = limits[_physlib_sweep_slot_upper_z] - 2;
	upper.words[3] = limits[_physlib_sweep_slot_upper_z] - 2;
	upper.words[2] = upper_y;

	s_physlib_sweep_box_slots *end = boxes + count;
	s_physlib_sweep_box_slots *input = boxes;
	s_physlib_sweep_box_slots *output;
	output = boxes;
	for (; !(input >= end); ++input, ++output)
	{
		mask.m64_u16[1] = mask.m64_u16[0] = k_physlib_sweep_keep_x_change;
		__m64 x_changes = _m_pcmpgtw(input->x_and_owner(), lower.x_and_owner());
		mask.m64_u16[3] = mask.m64_u16[2] = k_physlib_sweep_discard_owner_change;
		x_changes = _m_paddw(x_changes, _m_pcmpgtw(input->x_and_owner(), upper.x_and_owner()));
		x_changes = _m_pand(x_changes, mask);
		__m64 yz_changes = _m_paddw(_m_pcmpgtw(input->yz_slots(), lower.yz_slots()),
			_m_pcmpgtw(input->yz_slots(), upper.yz_slots()));
		output->yz_slots() = _m_psubw(input->yz_slots(), yz_changes);
		output->x_and_owner() = _m_psubw(input->x_and_owner(), x_changes);
	}
	_m_empty();
}

// Each slot moves back once for every removed endpoint that preceded it on the same axis.
// @retail 0x2dfdc0
void c_physlib_sweep_index_updater::physlib_sweep_shift_slots_down(s_physlib_sweep_box_slots *boxes, long count, unsigned short const *limits)
{
	s_physlib_sweep_box_slots lower, upper;
	__declspec(align(16)) __m64 mask;
	lower.words[5] = lower.words[4] = limits[_physlib_sweep_slot_lower_x];
	lower.words[2] = lower.words[0] = limits[_physlib_sweep_slot_lower_y];
	lower.words[3] = lower.words[1] = limits[_physlib_sweep_slot_lower_z];
	upper.words[5] = upper.words[4] = limits[_physlib_sweep_slot_upper_x];
	unsigned short upper_y;
	upper_y = limits[_physlib_sweep_slot_upper_y];
	upper.words[0] = upper_y;
	// The mask discards both comparisons against the owner word.
	lower.x_and_owner().m64_i32[1] = -1;
	upper.words[1] = limits[_physlib_sweep_slot_upper_z];
	upper.words[3] = limits[_physlib_sweep_slot_upper_z];
	upper.words[2] = upper_y;
	upper.x_and_owner().m64_i32[1] = -1;

	s_physlib_sweep_box_slots *end = boxes + count;
	s_physlib_sweep_box_slots *input = boxes;
	s_physlib_sweep_box_slots *output;
	output = boxes;
	for (; !(input >= end); ++input, ++output)
	{
		mask.m64_u16[1] = mask.m64_u16[0] = k_physlib_sweep_keep_x_change;
		__m64 x_changes = _m_pcmpgtw(input->x_and_owner(), lower.x_and_owner());
		mask.m64_u16[3] = mask.m64_u16[2] = k_physlib_sweep_discard_owner_change;
		x_changes = _m_paddw(x_changes, _m_pcmpgtw(input->x_and_owner(), upper.x_and_owner()));
		x_changes = _m_pand(x_changes, mask);
		__m64 yz_changes = _m_paddw(_m_pcmpgtw(input->yz_slots(), lower.yz_slots()),
			_m_pcmpgtw(input->yz_slots(), upper.yz_slots()));
		output->yz_slots() = _m_paddw(input->yz_slots(), yz_changes);
		output->x_and_owner() = _m_paddw(input->x_and_owner(), x_changes);
	}
	_m_empty();
}
