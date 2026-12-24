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
	return g_physical_memory_stages.stage_tops[g_physical_memory_stages.heap_depth] - g_physical_memory_stages.stage_bottoms[g_physical_memory_stages.heap_depth];
}

/* takes size bytes, rounded up to whole pages, from the top of the current
   stage; NULL when it is full */
__forceinline void *physical_memory_malloc_fixed(long size, dword protect)
{
	void *result = NULL;
	long stage = g_physical_memory_stages.heap_depth;
	long limit = g_physical_memory_stages.stage_bottoms[stage];
	long *top = &g_physical_memory_stages.stage_tops[stage];
	long aligned_size = (size + 0xfff) & 0xfffff000;
	long address = g_physical_memory_stages.stage_tops[stage] - aligned_size;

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
	long stage = g_physical_memory_stages.heap_depth;
	long next = g_physical_memory_stages.heap_depth + 1;
	g_physical_memory_stages.stage_bottoms[stage + 1] = g_physical_memory_stages.stage_bottoms[stage];
	g_physical_memory_stages.stage_tops[g_physical_memory_stages.heap_depth + 1] = g_physical_memory_stages.stage_tops[g_physical_memory_stages.heap_depth];
	g_physical_memory_stages.heap_depth = next;
}

#endif
