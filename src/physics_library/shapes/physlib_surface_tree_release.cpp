// @flags /O2 /GL-
// Shapes share a surface tree. Dropping the last reference returns the tree to the allocator.

#include "physics_allocator.h"
#include "physlib_counted_tree.h"

// The first two entries of the shared allocator handle objects freed without a size.
class c_physlib_tree_allocator
{
public:
	virtual void *allocate(long size, long tag) = 0;
	virtual void free_object(void *object) = 0;
};

// @retail 0x3009c0
void c_physlib_counted_tree::drop_one_reference()
{
	if (--reference_count == 0)
	{
		c_physlib_tree_allocator *allocator = (c_physlib_tree_allocator *)g_physlib_memory_allocator;
		allocator->free_object(this);
	}
}
