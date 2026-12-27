// @flags /O2 /GL-
// This file frees the memory of shape pair agents and holds the empty callback that several classes share.
// A shape pair agent keeps its allocation size at byte offset 4 so the allocator can reclaim its block.

#include "physics_allocator.h"
#include "pair_agent_base.h"

// Returns the agent's block to the allocator.
// @retail 0x2dae10
void __cdecl havok_pair_agent_free_block(s_havok_block_header *block)
{
	havok_allocator()->release(block, block->allocation_size, c_havok_pair_agent_base::block_category);
}

// Does nothing. Pair agents with no filter to update call it for a filter change, and the contact listener
// shape calls it for ray queries.
// @retail 0x2dae30 standard
void c_havok_pair_cast_agent::ignore_filter_change(
	void const *first_argument, void const *second_argument, void const *third_argument)
{
}
