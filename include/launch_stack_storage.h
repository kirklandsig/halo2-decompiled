/* The physical memory allocator keeps the bounds of free memory for up to five nested stages.
   A new stage inherits both bounds. Popping it releases all its allocations at once. */

#ifndef LAUNCH_STACK_STORAGE_H
#define LAUNCH_STACK_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

enum { k_physical_memory_stage_count = 5 };

/* The allocator keeps one pair of free addresses per stage within the reserved physical range. */
struct s_physical_memory_globals
{
	long heap_depth; /* Index of the current stage, starting at zero. */
	long base_address;
	long memory_limit; /* First address past the reserved range. */
	/* Each stage allocates upward from its lowest free address. */
	long stage_bottoms[k_physical_memory_stage_count];
	/* Each stage also allocates downward from this upper bound. */
	long stage_tops[k_physical_memory_stage_count];
};

typedef s_physical_memory_globals s_launch_stack_storage;

CHECK_OFFSET(s_launch_stack_storage, heap_depth, 0x0);
CHECK_OFFSET(s_launch_stack_storage, stage_bottoms, 0xc);
CHECK_OFFSET(s_launch_stack_storage, stage_tops, 0x20);
CHECK_SIZE(s_launch_stack_storage, 0x34);

extern s_physical_memory_globals g_physical_memory_stages;

#endif
