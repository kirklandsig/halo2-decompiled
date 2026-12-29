/* The physical memory allocator keeps the bounds of free memory for up to five nested stages.
   A new stage inherits both bounds. Popping it releases all its allocations at once. */

#ifndef PHYSICAL_MEMORY_BOUNDS_H
#define PHYSICAL_MEMORY_BOUNDS_H

#include "layout_checks.h"
#include "base_definitions.h"

enum
{
	k_physical_memory_stage_count = 5,
	k_physical_page_size = 4096  /* bytes. Fixed allocations take whole pages. */
};

/* Set in the address through which the processor reaches a place in physical memory. The bounds below lack it. */
#define k_physical_address_flag 0x80000000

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

CHECK_OFFSET(s_physical_memory_globals, heap_depth, 0x0);
CHECK_OFFSET(s_physical_memory_globals, stage_bottoms, 0xc);
CHECK_OFFSET(s_physical_memory_globals, stage_tops, 0x20);
CHECK_SIZE(s_physical_memory_globals, 0x34);

extern s_physical_memory_globals g_physical_memory_stages;

#endif
