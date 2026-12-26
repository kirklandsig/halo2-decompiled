/* The scratch and physical memory pools track how many bytes physics uses for overflow allocations. */

#ifndef HAVOK_OVERFLOW_USAGE_H
#define HAVOK_OVERFLOW_USAGE_H

class c_havok_fixed_memory;

extern c_havok_fixed_memory *g_havok_physical_pool;

/* Sum live allocations in both pools, excluding their tables. An absent pool contributes zero. */
long __fastcall havok_overflow_bytes_used(void);

#endif
