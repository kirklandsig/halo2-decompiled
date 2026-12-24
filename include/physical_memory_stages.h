/* PHYSICAL_MEMORY_STAGES.H: the physical memory map (physical_memory_stages.cpp):
   allocations from the top of the current stage's heap. Retail inlines these
   everywhere without merging their loads with the caller's. */

#ifndef PHYSICAL_MEMORY_STAGES_H
#define PHYSICAL_MEMORY_STAGES_H

#include "globals.h"
#include <xtl.h>

__declspec(noinline) void physical_memory_reserve_game_range(void);

/* the bytes left in the current stage */
__forceinline long physical_memory_available(void)
{
	return g_physical_memory_stages.field_20[g_physical_memory_stages.field_0] - g_physical_memory_stages.field_c_6[g_physical_memory_stages.field_0];
}

/* takes size bytes, rounded up to whole pages, from the top of the current
   stage; NULL when it is full */
__forceinline void *physical_memory_malloc_fixed(long size, dword protect)
{
	void *result = NULL;
	long stage = g_physical_memory_stages.field_0;
	long limit = g_physical_memory_stages.field_c_6[stage];
	long *top = &g_physical_memory_stages.field_20[stage];
	long aligned_size = (size + 0xfff) & 0xfffff000;
	long address = g_physical_memory_stages.field_20[stage] - aligned_size;

	if (address >= limit)
	{
		*top = address;
		result = (void *)address;
		if (address)
		{
			result = (void *)(address | 0x80000000);
			if (result)
			{
				XPhysicalProtect(result, aligned_size, protect);
			}
		}
	}
	return result;
}

/* starts a new stage with the bounds of the current one */
__forceinline void physical_memory_begin_nested_heap(void)
{
	long stage = g_physical_memory_stages.field_0;
	long next = g_physical_memory_stages.field_0 + 1;
	g_physical_memory_stages.field_c_6[stage + 1] = g_physical_memory_stages.field_c_6[stage];
	g_physical_memory_stages.field_20[g_physical_memory_stages.field_0 + 1] = g_physical_memory_stages.field_20[g_physical_memory_stages.field_0];
	g_physical_memory_stages.field_0 = next;
}

#endif
