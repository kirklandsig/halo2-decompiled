/* The physical memory allocator keeps the bounds of free memory for up to five nested stages.
   A new stage inherits both bounds. Popping it releases all its allocations at once. */

#ifndef LAUNCH_STACK_STORAGE_H
#define LAUNCH_STACK_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_physical_memory_globals
{
	long heap_depth;
	long base_address;
	long memory_limit;
	/* Gives the lowest free address of each stage of physical memory */
	long stage_bottoms[5];
	/* Gives the address each stage of physical memory allocates down from */
	long stage_tops[5];
};

extern s_physical_memory_globals g_physical_memory_stages;
typedef s_physical_memory_globals s_launch_stack_storage;

typedef char assert_launch_stack_offset_0[(offsetof(s_launch_stack_storage, heap_depth) == 0x0) ? 1 : -1];
typedef char assert_launch_stack_offset_c[(offsetof(s_launch_stack_storage, stage_bottoms) == 0xc) ? 1 : -1];
typedef char assert_launch_stack_offset_20[(offsetof(s_launch_stack_storage, stage_tops) == 0x20) ? 1 : -1];
typedef char assert_launch_stack_size[(sizeof(s_launch_stack_storage) == 0x34) ? 1 : -1];

#endif
