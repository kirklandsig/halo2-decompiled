/* Reports the bytes physics uses for overflow allocations in the scratch and physical memory pools.
   An allocation overflows when the runtime page pool cannot serve it.
   Also declares the pointer to the physical overflow pool. */

#ifndef PHYSLIB_OVERFLOW_USAGE_H
#define PHYSLIB_OVERFLOW_USAGE_H

class c_physlib_fixed_memory;

extern c_physlib_fixed_memory *g_physlib_physical_pool;

/* Sum the requested bytes of live allocations, excluding alignment gaps and tables. An absent pool adds zero. */
long __fastcall physlib_overflow_bytes_used(void);

#endif
