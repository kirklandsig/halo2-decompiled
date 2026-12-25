// @flags /O2 /Gr

#include "bit_vector.h"

/* Keeps the bits that are set in both a and b. bit_count is rounded up to whole dwords. */
// @retail 0x1c2330
void bit_vector_intersect(dword *result, dword *a, dword *b, long bit_count)
{
	long count = (bit_count + 31) >> 5;
	long i;

	for (i = 0; i < count; i++)
	{
		result[i] = a[i] & b[i];
	}
}
