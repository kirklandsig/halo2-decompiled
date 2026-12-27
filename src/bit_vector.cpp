// @flags /O2 /Gr
// Intersects two bit vectors (arrays of dwords, one bit per element).

#include "bit_vector.h"

/* Intersects two bit vectors. Either input can also be the output. The last dword is intersected
   in full, including any bits beyond bit_count. */
// @retail 0x1c2330
void bit_vector_intersect(dword *result, dword *first_bits, dword *second_bits, long bit_count)
{
	long word_count = (bit_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift;
	long i;

	for (i = 0; i < word_count; i++)
	{
		result[i] = first_bits[i] & second_bits[i];
	}
}
