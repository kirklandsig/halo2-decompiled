// @flags /O2 /Gr
/* HAVOK_OVERFLOW_USAGE.CPP */

#include "base_definitions.h"
#include "globals.h"
#include "havok_memory_pools.h"

/* Havok's fixed buffer in physical memory (havok_memory_pools.cpp makes it) */
c_havok_fixed_memory *g_havok_physical_pool;

/* the bytes in use: the allocation table (8 bytes an entry) grows down from
   the end of the buffer, and each entry's second word is its size */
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

// Returns the combined size of live allocations in the scratch and physical memory pools.
// @retail 0x147090
long havok_overflow_bytes_used(void)
{
	long a = 0;

	if (g_havok_scratch_pool)
		a = list_total(g_havok_scratch_pool);

	return (g_havok_physical_pool ? list_total(g_havok_physical_pool) : 0) + a;
}
