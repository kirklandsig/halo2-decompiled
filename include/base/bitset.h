/* Base 2 logarithms and operations on arrays of bits, numbered from the low bit of the first dword. */

#ifndef BITSET_H
#define BITSET_H

#include "base_definitions.h"

/* Returns the index of the highest set bit of a value, which is its logarithm rounded down. Gives 0 for 0. */
long __fastcall log2_floor(dword value);

/* Returns the number of bits needed for an index below count. Counts of zero or one still take one bit. */
long __fastcall bit_count_for_index_range(dword count);

/* Writes the bitwise OR of first_bits and second_bits to destination, overwriting the last dword in full,
   including bits beyond bit_count. Either input can also be the destination. */
void __fastcall bitset_or(const dword *first_bits, const dword *second_bits, dword *destination, long bit_count);

/* Returns the number of set bits below bit_count. Requires a positive bit_count. */
long __fastcall bit_vector_count_bits(const dword *bits, long bit_count);

/* Returns the highest set bit below bit_count, or NONE. Requires a positive bit_count. */
long __fastcall bit_vector_highest_set_bit(const dword *bits, long bit_count);

#endif
