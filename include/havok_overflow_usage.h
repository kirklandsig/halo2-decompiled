/* Reports the bytes physics uses for overflow allocations in the scratch and physical memory pools.
   An allocation overflows when the runtime page pool cannot serve it.
   Also declares the pointer to the physical overflow pool. */

#ifndef HAVOK_OVERFLOW_USAGE_H
#define HAVOK_OVERFLOW_USAGE_H

class c_havok_fixed_memory;

extern c_havok_fixed_memory *g_havok_physical_pool;

/* Sum the requested bytes of live allocations, excluding alignment gaps and tables. An absent pool adds zero. */
long __fastcall havok_overflow_bytes_used(void);

#endif
