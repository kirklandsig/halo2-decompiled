// @flags /O2 /GL-
// Havok (third-party physics library): dropping a reference, handing the
// object to the allocator with the last one.
#include "physics_allocator.h"

class c_havok_tree_allocator
{
public:
	virtual void slot0() = 0;
	virtual void free_object(void *object) = 0;
};

class c_havok_counted_tree
{
public:
	char unknown0[0x24];
	long reference_count;

	void drop_one_reference();
};

// @retail 0x3009c0
void c_havok_counted_tree::drop_one_reference()
{
	if (--reference_count == 0)
	{
		c_havok_tree_allocator *allocator = (c_havok_tree_allocator *)g_havok_memory_allocator;
		allocator->free_object(this);
	}
}
