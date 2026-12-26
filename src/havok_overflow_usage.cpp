// @flags /O2 /Gr
/* The scratch and physical memory pools track how many bytes physics uses for overflow allocations. */

#include "base_definitions.h"
#include "globals.h"
#include "havok_memory_pools.h"
#include "havok_overflow_usage.h"

/* havok_memory_pools.cpp creates this fixed buffer in physical memory. */
c_havok_fixed_memory *g_havok_physical_pool;

#define k_fixed_memory_entry_words 2

/* The allocation table grows backward from the end of the buffer. The second word of each
   8-byte entry gives the allocation size in bytes. */
static long list_total(c_havok_fixed_memory *pool)
{
	long total = 0;
	long count = pool->m_count;

	if (count > 0)
	{
		long *entry_size = (long *)((byte *)pool->m_buffer + pool->m_size) - 1;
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
long havok_overflow_bytes_used(void)
{
	long scratch_bytes = 0;

	if (g_havok_scratch_pool)
		scratch_bytes = list_total(g_havok_scratch_pool);

	return (g_havok_physical_pool ? list_total(g_havok_physical_pool) : 0) + scratch_bytes;
}
