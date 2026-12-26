/* Base 2 logarithms and operations on arrays of bits, numbered from the low bit of the first dword. */

#ifndef BITSET_H
#define BITSET_H

#include "base_definitions.h"

/* Returns the index of the highest set bit of a value, which is its logarithm rounded down. Gives 0 for 0. */
long __fastcall log2_floor(dword value);

/* Bits needed for an index below count. Counts of zero or one still take one bit. */
long __fastcall bit_count_for_index_range(dword count);

/* Combines two bit vectors into one that has the set bits of both. Always writes whole dwords. */
void __fastcall bitset_or(const dword *first_bits, const dword *second_bits, dword *destination, long bit_count);

/* Requires a positive bit_count. Unused high bits in the last dword do not count. */
long __fastcall bit_vector_count_bits(const dword *bits, long bit_count);

/* Returns the highest set bit below bit_count, or NONE. Requires a positive bit_count. */
long __fastcall bit_vector_highest_set_bit(const dword *bits, long bit_count);

#endif
