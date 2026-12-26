/* The game divides physical memory into stages. Map tags take space from the bottom of the
   current stage and fixed allocations from the top. Returning to the parent frees both together. */

#ifndef PHYSICAL_MEMORY_STAGES_H
#define PHYSICAL_MEMORY_STAGES_H

#include "globals.h"
#include <xtl.h>

#define k_physical_page_offset_mask 0xfff
#define k_physical_page_base_mask 0xfffff000
#define k_physical_address_flag 0x80000000

/* Reserves the game range and starts the first stage with all of it free, without checking the reservation. */
__declspec(noinline) void physical_memory_reserve_game_range(void);

/* The functions are forced inline and read the globals again each time to match the original's code. */

/* Returns the bytes left between the two allocation fronts in this stage. */
__forceinline long physical_memory_available(void)
{
	return g_physical_memory_stages.stage_tops[g_physical_memory_stages.heap_depth] -
		g_physical_memory_stages.stage_bottoms[g_physical_memory_stages.heap_depth];
}

/* Takes size bytes from the top of the stage, rounded up to 4 KB pages. A nonzero address gets its
   high bit set and the requested page protection. Returns NULL if the stage lacks room or the address
   is zero. In the latter case the allocation still lowers the top. */
__forceinline void *physical_memory_malloc_fixed(long size, dword protect)
{
	void *result = NULL;
	long stage = g_physical_memory_stages.heap_depth;
	long limit = g_physical_memory_stages.stage_bottoms[stage];
	long *top = &g_physical_memory_stages.stage_tops[stage];
	long aligned_size = (size + k_physical_page_offset_mask) & k_physical_page_base_mask;
	long address = g_physical_memory_stages.stage_tops[stage] - aligned_size;

	if (address >= limit)
	{
		*top = address;
		result = (void *)address;
		if (address)
		{
			result = (void *)(address | k_physical_address_flag);
			if (result)
			{
				XPhysicalProtect(result, aligned_size, protect);
			}
		}
	}
	return result;
}

/* Starts a new stage with the bounds of the current one, so that what is taken from now on can be given back
   all at once. There is room for five stages, which is not checked. */
__forceinline void physical_memory_begin_nested_heap(void)
{
	long stage = g_physical_memory_stages.heap_depth;
	long next = g_physical_memory_stages.heap_depth + 1;
	g_physical_memory_stages.stage_bottoms[stage + 1] = g_physical_memory_stages.stage_bottoms[stage];
	g_physical_memory_stages.stage_tops[g_physical_memory_stages.heap_depth + 1] =
		g_physical_memory_stages.stage_tops[g_physical_memory_stages.heap_depth];
	g_physical_memory_stages.heap_depth = next;
}

#endif
