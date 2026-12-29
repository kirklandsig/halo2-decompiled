// @flags /O2 /GL-
// This file frees the memory of shape pair agents and holds the empty callback that several classes share.
// The physics library can keep such an agent for a pair of shapes that may touch.
// A shape pair agent keeps its allocation size at byte offset 4 so the allocator can reclaim its block.

#include "physics_allocator.h"
#include "pair_agent_base.h"

// Returns the agent's block to the allocator.
// @retail 0x2dae10
void __cdecl physlib_pair_agent_free_block(s_physlib_block_header *block)
{
	physlib_allocator()->release(block, block->allocation_size, k_physlib_pair_agent_memory_class);
}

// Does nothing. Pair agents with no filter to update call it for a filter change, and the contact listener
// shape calls it for ray queries.
// @retail 0x2dae30 standard
void c_physlib_pair_cast_agent::ignore_filter_change(
	void const *first_argument, void const *second_argument, void const *third_argument)
{
}
