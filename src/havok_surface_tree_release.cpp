// @flags /O2 /GL-
// Shapes share a surface tree. The last shape to drop its reference returns the tree to the allocator.

#include "physics_allocator.h"

class c_havok_tree_allocator
{
public:
	virtual void slot0() = 0;
	virtual void free_object(void *object) = 0;
};

#include "havok_counted_tree.h"

// @retail 0x3009c0
void c_havok_counted_tree::drop_one_reference()
{
	if (--reference_count == 0)
	{
		c_havok_tree_allocator *allocator = (c_havok_tree_allocator *)g_havok_memory_allocator;
		allocator->free_object(this);
	}
}
