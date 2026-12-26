// @flags /O2 /GL-
// A shape pair agent keeps its allocation size at byte offset 4 so the allocator can reclaim its block.

#include "physics_allocator.h"
#include "pair_agent_base.h"

struct s_havok_pair_agent_block
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

// @retail 0x2dae10
void __cdecl havok_pair_agent_free_block(s_havok_pair_agent_block *block)
{
	havok_allocator()->release(block, block->allocation_size, c_havok_pair_agent_base::block_category);
}

// Used as the filter-update callback by pair agents that have no filter to update.
// @retail 0x2dae30 standard
void c_havok_pair_cast_agent::callback_ignore_three_arguments(
	void const *first_body, void const *second_body, void const *input)
{
}
