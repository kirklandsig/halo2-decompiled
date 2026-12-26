// @flags /O2 /Gr

#include "bit_vector.h"

#define k_bits_per_dword_shift 5

/* Keeps the bits that are set in both vectors. bit_count is rounded up to whole dwords. */
// @retail 0x1c2330
void bit_vector_intersect(dword *result, dword *first_bits, dword *second_bits, long bit_count)
{
	long word_count = (bit_count + 31) >> k_bits_per_dword_shift;
	long i;

	for (i = 0; i < word_count; i++)
	{
		result[i] = first_bits[i] & second_bits[i];
	}
}
