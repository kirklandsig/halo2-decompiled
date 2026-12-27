// @flags /O2 /Gr
/* Base 2 logarithms of whole numbers, and operations on bit vectors: arrays of dwords that hold bit_count
   bits, the lowest bit of the first dword first. */

#include "base_definitions.h"
#include "bitset.h"
#include "bit_vector.h"

#define k_dword_all_bits 0xffffffff

/* Returns the index of the highest set bit of a value, which is its logarithm rounded down. Gives 0 for 0. */
// @retail 0x13e3a0
long log2_floor(dword value)
{
	long result = 0;
	if (value > 0)
	{
		dword copy = value;
		while (copy != 1)
		{
			copy >>= 1;
			result++;
		}
	}
	return result;
}

/* Returns the number of bits that hold any index below count, but at least 1. */
// @retail 0x13e3c0
long bit_count_for_index_range(dword count)
{
	long result = 0;
	if (count > 1)
	{
		count--;
		while (count != 1)
		{
			count >>= 1;
			result++;
		}
	}
	return result + 1;
}

/* Combines two bit vectors into one that has the set bits of both. Always writes whole dwords. */
// @retail 0x13e3e0
void bitset_or(const dword *first_bits, const dword *second_bits, dword *destination, long bit_count)
{
	for (long i = ((bit_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) - 1; i >= 0; i--)
	{
		destination[i] = second_bits[i] | first_bits[i];
	}
}

/* Returns the mask of the bits that a vector of bit_count bits uses in its last dword. */
static dword bit_mask_for_count(long bit_count)
{
	long remainder = bit_count & k_bit_vector_dword_mask;
	dword mask = k_dword_all_bits;
	if (remainder > 0)
	{
		mask >>= k_bit_vector_dword_bits - remainder;
	}
	return mask;
}

/* Counts the set bits in a 32-bit word by summing bit pairs, groups of four bits, bytes and halfwords.
   Each mask keeps the low half of every group. The shift brings the high half down beside its
   partner in the sum. Each group has room for its own count without carrying into the next group. */
static dword popcount32(dword value)
{
	value = ((value >> 1) & 0x55555555) + (value & 0x55555555);
	value = ((value >> 2) & 0x33333333) + (value & 0x33333333);
	value = ((value >> 4) & 0x0f0f0f0f) + (value & 0x0f0f0f0f);
	value = ((value >> 8) & 0x00ff00ff) + (value & 0x00ff00ff);
	return (value >> 16) + (value & 0xffff);
}

/* Returns the number of set bits below bit_count. Requires a positive bit_count. Unused high bits in the last
   dword do not count. */
// @retail 0x13e420
long bit_vector_count_bits(const dword *bits, long bit_count)
{
	long dword_count = (bit_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift;
	long total = 0;
	for (long i = 0; i < dword_count - 1; i++)
	{
		total += popcount32(bits[i]);
	}
	return total + popcount32(bits[dword_count - 1] & bit_mask_for_count(bit_count));
}

/* Returns the index of the highest set bit of a value, or NONE for 0. */
static long highest_set_bit(dword value)
{
	long result = NONE;
	if (value)
	{
		__asm { bsr eax, value }
		__asm { mov result, eax }
	}
	return result;
}

/* Returns the highest set bit index below bit_count, or NONE if none is set. Requires a positive bit_count. */
// @retail 0x13e530
long bit_vector_highest_set_bit(const dword *bits, long bit_count)
{
	long dword_count = (bit_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift;
	long result = highest_set_bit(bits[dword_count - 1] & bit_mask_for_count(bit_count));
	if (result >= 0)
	{
		result += dword_count * k_bit_vector_dword_bits - k_bit_vector_dword_bits;
	}
	if (result == NONE)
	{
		long i = dword_count - 2;
		do
		{
			if (i < 0)
			{
				break;
			}
			result = highest_set_bit(bits[i]);
			if (result >= 0)
			{
				result += i * k_bit_vector_dword_bits;
			}
			i--;
		}
		while (result == NONE);
	}
	return result;
}
