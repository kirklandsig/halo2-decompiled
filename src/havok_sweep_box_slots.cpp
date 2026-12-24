// @flags /O2 /GL-
// The sweep stores the position of each box endpoint in a sorted list for its axis.
// Inserting or removing a box can shift each remaining endpoint by up to two slots.
#include <mmintrin.h>

// The first four words hold lower y, lower z, upper y and upper z. The second half holds both
// x slots followed by the owner, which the mask preserves.
struct __declspec(align(16)) s_havok_sweep_box_slots
{
	unsigned short words[8];

	__m64 &xy() { return *(__m64 *)&words[0]; }
	__m64 &z() { return *(__m64 *)&words[4]; }
};

#include "sweep_index_updater.h"

// The limits are the final insertion slots. The upper slot already includes the shift from
// inserting the lower endpoint, so its comparison uses the limit minus two instead of minus one.
// @retail 0x2dfcc0
void c_havok_sweep_index_updater::havok_sweep_shift_slots_up(s_havok_sweep_box_slots *boxes, long count, unsigned short const *limits)
{
	s_havok_sweep_box_slots lower, upper;
	__declspec(align(16)) __m64 mask;
	lower.words[5] = lower.words[4] = limits[4] - 1;
	lower.words[2] = lower.words[0] = limits[0] - 1;
	lower.words[3] = lower.words[1] = limits[1] - 1;
	upper.words[5] = upper.words[4] = limits[5] - 2;
	unsigned short upper_x;
	upper_x = limits[2] - 2;
	upper.words[0] = upper_x;
	upper.words[1] = limits[3] - 2;
	upper.words[3] = limits[3] - 2;
	upper.words[2] = upper_x;
	s_havok_sweep_box_slots *end = (s_havok_sweep_box_slots *)boxes + count;
	s_havok_sweep_box_slots *input = boxes;
	s_havok_sweep_box_slots *output;
	output = boxes;
	for (; !(input >= end); ++input, ++output)
	{
		mask.m64_u16[1] = mask.m64_u16[0] = 0xffff;
		__m64 z = _m_pcmpgtw(input->z(), lower.z());
		mask.m64_u16[3] = mask.m64_u16[2] = 0;
		z = _m_paddw(z, _m_pcmpgtw(input->z(), upper.z()));
		z = _m_pand(z, mask);
		__m64 xy = _m_paddw(_m_pcmpgtw(input->xy(), lower.xy()), _m_pcmpgtw(input->xy(), upper.xy()));
		output->xy() = _m_psubw(input->xy(), xy);
		output->z() = _m_psubw(input->z(), z);
	}
	_m_empty();
}

// Each slot moves back once for every removed endpoint that preceded it on the same axis.
// @retail 0x2dfdc0
void c_havok_sweep_index_updater::havok_sweep_shift_slots_down(s_havok_sweep_box_slots *boxes, long count, unsigned short const *limits)
{
	s_havok_sweep_box_slots lower, upper;
	__declspec(align(16)) __m64 mask;
	lower.words[5] = lower.words[4] = limits[4];
	lower.words[2] = lower.words[0] = limits[0];
	lower.words[3] = lower.words[1] = limits[1];
	upper.words[5] = upper.words[4] = limits[5];
	unsigned short upper_x;
	upper_x = limits[2];
	upper.words[0] = upper_x;
	lower.z().m64_i32[1] = -1;
	upper.words[1] = limits[3];
	upper.words[3] = limits[3];
	upper.words[2] = upper_x;
	upper.z().m64_i32[1] = -1;
	s_havok_sweep_box_slots *end = (s_havok_sweep_box_slots *)boxes + count;
	s_havok_sweep_box_slots *input = boxes;
	s_havok_sweep_box_slots *output;
	output = boxes;
	for (; !(input >= end); ++input, ++output)
	{
		mask.m64_u16[1] = mask.m64_u16[0] = 0xffff;
		__m64 z = _m_pcmpgtw(input->z(), lower.z());
		mask.m64_u16[3] = mask.m64_u16[2] = 0;
		z = _m_paddw(z, _m_pcmpgtw(input->z(), upper.z()));
		z = _m_pand(z, mask);
		__m64 xy = _m_paddw(_m_pcmpgtw(input->xy(), lower.xy()), _m_pcmpgtw(input->xy(), upper.xy()));
		output->xy() = _m_paddw(input->xy(), xy);
		output->z() = _m_paddw(input->z(), z);
	}
	_m_empty();
}
