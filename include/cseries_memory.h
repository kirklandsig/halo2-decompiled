/* Byte comparison for blocks of memory such as saved preferences. */

#ifndef CSERIES_MEMORY_H
#define CSERIES_MEMORY_H

/* Returns zero for equal blocks. The first differing byte gives a negative result if left is smaller,
   positive if left is larger. */
long __fastcall memory_compare_blocks(void const *left, void const *right, long byte_count);

#endif
