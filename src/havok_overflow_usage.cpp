// @flags /O2 /Gr
/* The scratch and physical memory pools track how many bytes physics uses for overflow allocations. */

#include "base_definitions.h"
#include "globals.h"
#include "havok_memory_pools.h"
#include "havok_overflow_usage.h"

/* havok_memory_pools.cpp creates this fixed buffer in physical memory. */
c_havok_fixed_memory *g_havok_physical_pool;

/* The allocation table grows backward from the end of the buffer. The second word of each
   8-byte entry gives the allocation size in bytes. */
static long list_total(c_havok_fixed_memory *list)
{
	long total = 0;
	long count = list->m_count;

	if (count > 0)
	{
		long *p = (long *)((byte *)list->m_buffer + list->m_size) - 1;
		do
		{
			total += *p;
			p -= 2;
			count--;
		}
		while (count);
	}
	return total;
}

// The total counts live allocations and excludes the tables themselves.
// @retail 0x147090
long havok_overflow_bytes_used(void)
{
	long a = 0;

	if (g_havok_scratch_pool)
		a = list_total(g_havok_scratch_pool);

	return (g_havok_physical_pool ? list_total(g_havok_physical_pool) : 0) + a;
}
