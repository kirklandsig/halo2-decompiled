/* Tests and sets single bits in a byte, a word, a dword or a bit vector (an array of dwords with one bit per
   element), and intersects two bit vectors. Bit 0 is the lowest bit of the first dword. A setter clears the bit
   if value is false. No function checks that the bit lies within the storage. */

#ifndef BIT_VECTOR_H
#define BIT_VECTOR_H

#include "base_definitions.h"

#define k_bit_vector_dword_shift 5
#define k_bit_vector_dword_bits 32
#define k_bit_vector_dword_mask 31

/* Tells whether a bit of the vector is set. */
static inline bool bit_vector_test(dword const *vector, long bit)
{
	return (vector[bit >> k_bit_vector_dword_shift] & (1 << (bit & k_bit_vector_dword_mask))) != 0;
}

/* Tells whether a bit of one dword is set. */
static inline bool field_bit_test(dword flags, long bit)
{
	bool result = TEST_FIELD_BIT((flags >> bit) & 1);
	return result;
}

/* Sets or clears a bit of the vector. */
static inline void bit_vector_set(dword *vector, long bit, bool value)
{
	dword *word = &vector[bit >> k_bit_vector_dword_shift];
	if (value)
		*word |= 1 << (bit & k_bit_vector_dword_mask);
	else
		*word &= ~(1 << (bit & k_bit_vector_dword_mask));
}

/* Sets or clears one of the 8 bits of a byte. */
static inline void byte_flags_set(byte *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

/* Sets or clears one of the 16 bits of a word. */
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

/* dword_flag_set and word_flag_set set or clear one bit. bit_vector_has_bit tells whether a bit of the vector is set.
   The last two do the same as word_flags_set and bit_vector_test above. They are functions of their own in the
   original, so both forms stand. All three are defined in object_baked_lighting.cpp. */
void __fastcall dword_flag_set(dword *flags, long bit, bool value);
void __fastcall word_flag_set(word *flags, long bit, bool value);
bool __fastcall bit_vector_has_bit(const dword *flags, long bit);

#endif
