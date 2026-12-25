/* The physical memory allocator keeps the bounds of free memory for up to five nested stages.
   A new stage inherits both bounds. Popping it releases all its allocations at once. */

#ifndef LAUNCH_STACK_STORAGE_H
#define LAUNCH_STACK_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

struct s_physical_memory_globals
{
	long heap_depth;
	long base_address;
	long memory_limit;
	/* Each stage allocates upward from its lowest free address. */
	long stage_bottoms[5];
	/* Each stage also allocates downward from this upper bound. */
	long stage_tops[5];
};

extern s_physical_memory_globals g_physical_memory_stages;
typedef s_physical_memory_globals s_launch_stack_storage;

CHECK_OFFSET(s_launch_stack_storage, heap_depth, 0x0);
CHECK_OFFSET(s_launch_stack_storage, stage_bottoms, 0xc);
CHECK_OFFSET(s_launch_stack_storage, stage_tops, 0x20);
CHECK_SIZE(s_launch_stack_storage, 0x34);

#endif
