/* The comparison of two blocks of memory: 0 if they are equal, else the sign tells which is greater. */

#ifndef CSERIES_MEMORY_H
#define CSERIES_MEMORY_H

long __fastcall memory_compare_blocks(void const *a, void const *b, long size);

#endif
