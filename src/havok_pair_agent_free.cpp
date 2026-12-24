// @flags /O2 /GL-
// Havok (third-party physics library): giving a reference-counted object's
// block back to the allocator, with the size the object keeps at +4.
#include "physics_allocator.h"
#include "pair_query_2f4380.h"

struct s_havok_pair_agent_block
{
	void *vtable;
	unsigned short allocation_size;
	short reference_count;
};

// Gives the block of a shape pair object back to the allocator, with the size it keeps.
// @retail 0x2dae10
void __cdecl havok_pair_agent_free_block(s_havok_pair_agent_block *object)
{
	havok_allocator()->release(object, object->allocation_size, 0x1a);
}

// Does nothing.
// @retail 0x2dae30 standard
void c_havok_pair_cast_agent::function_2dae30(void const *a, void const *b, void const *input)
{
}
