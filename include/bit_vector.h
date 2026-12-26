/* Tests and sets individual flags and intersects two bit vectors. Bits start at zero in the low end of
   the first dword. Pass false to clear a bit. Indices must be within the storage. */

#ifndef BIT_VECTOR_H
#define BIT_VECTOR_H

#include "base_definitions.h"

#define k_bit_vector_dword_shift 5
#define k_bit_vector_dword_bits 32
#define k_bit_vector_dword_mask 31

static inline bool bit_vector_test(dword const *vector, long bit)
{
	return (vector[bit >> k_bit_vector_dword_shift] & (1 << (bit & k_bit_vector_dword_mask))) != 0;
}

static inline bool field_bit_test(dword flags, long bit)
{
	bool result = TEST_FIELD_BIT((flags >> bit) & 1);
	return result;
}

static inline void bit_vector_set(dword *vector, long bit, bool value)
{
	dword *word = &vector[bit >> k_bit_vector_dword_shift];
	if (value)
		*word |= 1 << (bit & k_bit_vector_dword_mask);
	else
		*word &= ~(1 << (bit & k_bit_vector_dword_mask));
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

/* Keeps the bits set in both inputs, including those beyond bit_count in the last dword.
   Either input can also be the result. */
void __fastcall bit_vector_intersect(dword *result, dword *first_bits, dword *second_bits, long bit_count);

/* The setters set or clear one bit, and bit_vector_has_bit returns true if the bit is set.
   Bit numbers start at zero. The setters take bits 0 to 31 in a dword or 0 to 15 in a word.
   The test takes a bit number across an array of dwords. */
void __fastcall dword_flag_set(dword *flags, long bit, bool value);
void __fastcall word_flag_set(word *flags, long bit, bool value);
bool __fastcall bit_vector_has_bit(const dword *flags, long bit);

#endif
