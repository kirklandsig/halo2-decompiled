// @flags /O2 /Gr
/* Counts the bytes physics uses for overflow allocations in the scratch and physical memory pools.
   An allocation overflows when the runtime page pool cannot serve it. It then tries the scratch pool first
   and the physical pool last.
   Also defines the pointer to the physical overflow pool. */

#include "base_definitions.h"
#include "globals.h"
#include "physlib_memory_pools.h"
#include "physlib_overflow_usage.h"

/* physlib_memory_pools.cpp creates this fixed buffer in physical memory. */
c_physlib_fixed_memory *g_physlib_physical_pool;

#define k_fixed_memory_entry_words ((long)(sizeof(s_fixed_memory_entry) / sizeof(long)))

/* Adds up the sizes of the pool's live blocks. The table of entries grows backward from the end of the buffer.
   entry_size steps from the size in one entry to the size in the one before it. */
static long fixed_pool_live_bytes(c_physlib_fixed_memory *pool)
{
	long total = 0;
	long count = pool->m_count;

	if (count > 0)
	{
		long *entry_size = &((s_fixed_memory_entry *)((byte *)pool->m_buffer + pool->m_size))[-1].size;
		do
		{
			total += *entry_size;
			entry_size -= k_fixed_memory_entry_words;
			count--;
		}
		while (count);
	}
	return total;
}

// Sum the requested bytes of live allocations in both pools. Alignment gaps and table entries are excluded.
// @retail 0x147090
long physlib_overflow_bytes_used(void)
{
	long scratch_bytes = 0;

	if (g_physlib_scratch_pool)
		scratch_bytes = fixed_pool_live_bytes(g_physlib_scratch_pool);

	return (g_physlib_physical_pool ? fixed_pool_live_bytes(g_physlib_physical_pool) : 0) + scratch_bytes;
}
