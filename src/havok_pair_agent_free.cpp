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
void __cdecl havok_pair_agent_free_block(s_havok_pair_agent_block *object)
{
	havok_allocator()->release(object, object->allocation_size, 0x1a);
}

// Does nothing.
// @retail 0x2dae30 standard
void c_havok_pair_cast_agent::callback_ignore_three_arguments(void const *a, void const *b, void const *input)
{
}
