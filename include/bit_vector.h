/* testing and setting one bit of a bit vector held as dwords, which several files expand inline
   (src/ai_script_commands.cpp and src/path_obstacles_and_smoothing.cpp still carry their own copies), and setting one
   bit of a byte or a word of flags */

#ifndef BIT_VECTOR_H
#define BIT_VECTOR_H

#include "base_definitions.h"

/* whether the bit is set */
static inline bool bit_vector_test(dword const *vector, long bit)
{
	return (vector[bit >> 5] & (1 << (bit & 31))) != 0;
}

/* whether a bit of a flags field is set */
static inline bool field_bit_test(dword flags, long bit)
{
	bool result = TEST_FIELD_BIT((flags >> bit) & 1);
	return result;
}

/* sets or clears the bit */
static inline void bit_vector_set(dword *vector, long bit, bool value)
{
	dword *word = &vector[bit >> 5];
	if (value)
		*word |= 1 << (bit & 31);
	else
		*word &= ~(1 << (bit & 31));
}

/* sets or clears one bit of a byte of flags */
static inline void byte_flags_set(byte *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

/* sets or clears one bit of a word of flags */
static inline void word_flags_set(word *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

#endif
