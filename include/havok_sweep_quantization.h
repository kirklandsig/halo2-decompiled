#ifndef HAVOK_SWEEP_QUANTIZATION_H
#define HAVOK_SWEEP_QUANTIZATION_H
// Havok (third-party physics library): the three-axis sweep's shared inline
// pieces (havok_axis_sweep.h): quantizing a corner or a box to 16-bit words,
// clearing a bit array in 16-byte blocks, flipping and clearing a box's bit,
// and the y/z overlap test of two boxes. (src/havok_axis_sweep.cpp,
// src/havok_sweep_all_bounds.cpp, src/havok_sweep_box_membership.cpp, src/unknown_2e3370.cpp,
// src/havok_sweep_casts.cpp, src/havok_sweep_move_boxes.cpp, src/havok_sweep_batches.cpp)
#include <xmmintrin.h>
#include "havok_axis_sweep.h"

// a corner quantized to four 16-bit words
union s_havok_quantized_corner
{
	unsigned short words[4];
	unsigned __int64 whole;
};

// a box quantized: its lower words (the low bit cleared) and its upper words
// (the low bit set), widened to 32 bits
struct __declspec(align(16)) s_havok_bounds16
{
	unsigned long low[4];
	unsigned long high[4];
};

// a corner moved by `offset`, scaled, clamped between `floor` and `ceiling`
// and quantized: the float's integer part, above the bias, in 16-bit words
__forceinline void havok_sweep_quantize_corner(__m128 const &corner, __m128 const &offset, __m128 const &scale,
	__m128 const &floor, __m128 const &ceiling, s_havok_quantized_corner &out)
{
	__m128 const &bias = *(__m128 const *)g_havok_sweep_quantization_bias;
	union
	{
		__m128 vector;
		unsigned long lanes[4];
	} quantized;
	__m128 value = _mm_add_ps(corner, offset);
	value = _mm_mul_ps(value, scale);
	value = _mm_min_ps(value, ceiling);
	value = _mm_max_ps(value, floor);
	quantized.vector = _mm_add_ps(value, bias);
	out.words[0] = (short)(quantized.lanes[0] >> 7);
	out.words[1] = (short)(quantized.lanes[1] >> 7);
	out.words[2] = (short)(quantized.lanes[2] >> 7);
	out.words[3] = (short)(quantized.lanes[3] >> 7);
}

// both corners of a box, the lower one rounded down to an even word and the
// upper one up to an odd word
__forceinline void havok_sweep_quantize_box(c_havok_axis_sweep const *sweep, s_havok_sweep_bounds const &box, s_havok_bounds16 &out)
{
	s_havok_quantized_corner lower;
	s_havok_quantized_corner upper;
	havok_sweep_quantize_corner(box.lower, sweep->lower_offset, sweep->scale,
		*(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_box_ceiling, lower);
	havok_sweep_quantize_corner(box.upper, sweep->upper_offset, sweep->scale,
		*(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_box_ceiling, upper);
	out.low[0] = lower.words[0] & 0xfffe;
	out.low[1] = lower.words[1] & 0xfffe;
	out.low[2] = lower.words[2] & 0xfffe;
	out.high[0] = upper.words[0] | 1;
	out.high[1] = upper.words[1] | 1;
	out.high[2] = upper.words[2] | 1;
}

// zeroes `bytes` bytes (and up to 16 more) in 16-byte blocks
__forceinline void havok_sweep_clear_flag_blocks(void *block, long bytes)
{
	long blocks = bytes >> 4;
	__m128 const zero = _mm_setzero_ps();
	__m128 *cursor = (__m128 *)block;
	while (blocks >= 0)
	{
		_mm_store_ps((float *)cursor++, zero);
		blocks--;
	}
}

// flips box `id`'s bit
__forceinline void havok_sweep_toggle_box_bit(long *bits, int id)
{
	int const word = id >> 5;
	int const bit = 1 << (id & 31);
	bits[word] ^= bit;
}

// clears box `id`'s bit
__forceinline void havok_sweep_clear_box_bit(long *bits, int id)
{
	int const word = id >> 5;
	int const bit = 1 << (id & 31);
	bits[word] &= ~bit;
}

// sets `apart` non-zero when the boxes are apart on y or z: either difference
// of a box's upper words and the other's lower words goes negative
__forceinline void havok_sweep_has_yz_gap(s_havok_sweep_box const &box, s_havok_sweep_box const &other, unsigned long &apart)
{
	unsigned long const other_lower = ((unsigned long const *)other.slots)[0];
	unsigned long const box_lower = ((unsigned long const *)box.slots)[0];
	unsigned long box_upper = ((unsigned long const *)box.slots)[1];
	apart = ((unsigned long const *)other.slots)[1];
	box_upper -= other_lower;
	apart -= box_lower;
	apart |= box_upper;
	apart &= 0x80008000;
}

// non-zero when the boxes are apart on y or z
__forceinline unsigned long havok_sweep_has_yz_gap(s_havok_sweep_box const &box, s_havok_sweep_box const &other)
{
	unsigned long apart;
	havok_sweep_has_yz_gap(box, other, apart);
	return apart;
}

#endif
