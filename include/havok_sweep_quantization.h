/* The sweep converts world coordinates to 16-bit endpoints and tracks candidate boxes in a bit array.
   It uses the sorted y and z endpoint positions to reject boxes with a gap on either axis. */

#ifndef HAVOK_SWEEP_QUANTIZATION_H
#define HAVOK_SWEEP_QUANTIZATION_H

#include <xmmintrin.h>
#include "havok_axis_sweep.h"

enum
{
	k_havok_sweep_lane_count = 4,
	k_havok_sweep_fraction_bits = 7,
	k_havok_sweep_lower_mask = 0xfffe,
	k_havok_sweep_upper_flag = 1, // Set in the value of an upper endpoint.
	k_havok_sweep_cell_flag = 1, // Set in the owner of a grid cell's box. The other bits give the cell's byte offset.
	k_havok_sweep_block_shift = 4,
	k_havok_sweep_boxes_per_word = 1 << k_havok_sweep_word_shift,
	k_havok_sweep_bit_mask = k_havok_sweep_boxes_per_word - 1
};

#define k_havok_sweep_gap_mask 0x80008000

/* The four 16-bit coordinates share one 64-bit word. The first three hold x, y and z. */
union s_havok_quantized_corner
{
	unsigned short words[k_havok_sweep_lane_count];
	unsigned __int64 whole;
};

/* Box queries store each 16-bit endpoint in a 32-bit word. Only x, y and z are written. */
struct __declspec(align(16)) s_havok_bounds16
{
	unsigned long low[k_havok_sweep_lane_count];
	unsigned long high[k_havok_sweep_lane_count];
};

/* Converts a world corner to 16-bit coordinates and writes them to out. Offsets, scales and clamps each
   coordinate first. Adding the bias of 65536 then puts the integer part in bits 7 through 22
   of the sum. Rounding the sum can carry into the next integer. */
__forceinline void havok_sweep_quantize_corner(__m128 const &corner, __m128 const &offset, __m128 const &scale,
	__m128 const &floor, __m128 const &ceiling, s_havok_quantized_corner &out)
{
	__m128 const &bias = *(__m128 const *)g_havok_sweep_quantization_bias;
	union
	{
		__m128 vector;
		unsigned long lanes[k_havok_sweep_lane_count];
	} quantized;
	__m128 value = _mm_add_ps(corner, offset);
	value = _mm_mul_ps(value, scale);
	value = _mm_min_ps(value, ceiling);
	value = _mm_max_ps(value, floor);
	quantized.vector = _mm_add_ps(value, bias);
	out.words[0] = (short)(quantized.lanes[0] >> k_havok_sweep_fraction_bits);
	out.words[1] = (short)(quantized.lanes[1] >> k_havok_sweep_fraction_bits);
	out.words[2] = (short)(quantized.lanes[2] >> k_havok_sweep_fraction_bits);
	out.words[3] = (short)(quantized.lanes[3] >> k_havok_sweep_fraction_bits);
}

/* Converts a box's world bounds to six 16-bit sweep endpoints.
   The sweep offsets the upper corner by one extra step before clamping both corners to 0 through 65532.
   Clearing the low bit of lower endpoints and setting it on upper endpoints puts the lower end first
   when both quantize to the same coordinate. */
__forceinline void havok_sweep_quantize_box(c_havok_axis_sweep const *sweep,
	s_havok_bounds const &box, s_havok_bounds16 &out)
{
	s_havok_quantized_corner lower;
	s_havok_quantized_corner upper;
	havok_sweep_quantize_corner(box.lower, sweep->lower_offset, sweep->scale,
		*(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_box_ceiling, lower);
	havok_sweep_quantize_corner(box.upper, sweep->upper_offset, sweep->scale,
		*(__m128 const *)g_havok_sweep_coordinate_floor, *(__m128 const *)g_havok_sweep_box_ceiling, upper);
	out.low[0] = lower.words[0] & k_havok_sweep_lower_mask;
	out.low[1] = lower.words[1] & k_havok_sweep_lower_mask;
	out.low[2] = lower.words[2] & k_havok_sweep_lower_mask;
	out.high[0] = upper.words[0] | k_havok_sweep_upper_flag;
	out.high[1] = upper.words[1] | k_havok_sweep_upper_flag;
	out.high[2] = upper.words[2] | k_havok_sweep_upper_flag;
}

/* Clears bytes / 16 + 1 whole blocks of 16 bytes. The last block can start right behind the given bytes, so
   callers reserve up to 16 extra bytes for the final store. */
__forceinline void havok_sweep_clear_flag_blocks(void *block, long bytes)
{
	long blocks = bytes >> k_havok_sweep_block_shift;
	__m128 const zero = _mm_setzero_ps();
	__m128 *cursor = (__m128 *)block;
	while (blocks >= 0)
	{
		_mm_store_ps((float *)cursor++, zero);
		blocks--;
	}
}

__forceinline void havok_sweep_toggle_box_bit(long *bits, int id)
{
	int const word = id >> k_havok_sweep_word_shift;
	int const bit = 1 << (id & k_havok_sweep_bit_mask);
	bits[word] ^= bit;
}

__forceinline void havok_sweep_clear_box_bit(long *bits, int id)
{
	int const word = id >> k_havok_sweep_word_shift;
	int const bit = 1 << (id & k_havok_sweep_bit_mask);
	bits[word] &= ~bit;
}

/* Sets apart to zero if the boxes overlap on both y and z, or to a nonzero mask if either axis has a gap.
   Each subtraction compares the packed upper y and z slots with the other box's lower slots.
   A negative difference signals a gap. The mask keeps the sign bit of each 16-bit half.
   A borrow from y can affect z, so only the mask as a whole has a meaning. */
__forceinline void havok_sweep_has_yz_gap(s_havok_sweep_box const &box,
	s_havok_sweep_box const &other, unsigned long &apart)
{
	unsigned long const other_lower = ((unsigned long const *)other.slots)[0];
	unsigned long const box_lower = ((unsigned long const *)box.slots)[0];
	unsigned long box_upper = ((unsigned long const *)box.slots)[1];
	apart = ((unsigned long const *)other.slots)[1];
	box_upper -= other_lower;
	apart -= box_lower;
	apart |= box_upper;
	apart &= k_havok_sweep_gap_mask;
}

/* Returns zero for overlap on both y and z, or a nonzero mask for a gap on either axis. */
__forceinline unsigned long havok_sweep_has_yz_gap(s_havok_sweep_box const &box, s_havok_sweep_box const &other)
{
	unsigned long apart;
	havok_sweep_has_yz_gap(box, other, apart);
	return apart;
}

#endif
