/* Tests individual bits in a dword or an array of dwords. The setters change one bit in an array,
   byte or word, clearing it when value is false. Callers must supply an index within the storage. */

#ifndef BIT_VECTOR_H
#define BIT_VECTOR_H

#include "base_definitions.h"

static inline bool bit_vector_test(dword const *vector, long bit)
{
	return (vector[bit >> 5] & (1 << (bit & 31))) != 0;
}

static inline bool field_bit_test(dword flags, long bit)
{
	bool result = TEST_FIELD_BIT((flags >> bit) & 1);
	return result;
}

static inline void bit_vector_set(dword *vector, long bit, bool value)
{
	dword *word = &vector[bit >> 5];
	if (value)
		*word |= 1 << (bit & 31);
	else
		*word &= ~(1 << (bit & 31));
}

static inline void byte_flags_set(byte *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

static inline void word_flags_set(word *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

/* Keeps the bits that are set in both a and b. bit_count is rounded up to whole dwords. */
void __fastcall bit_vector_intersect(dword *result, dword *a, dword *b, long bit_count);

#endif
