// @flags /O2 /Ob1 /Gr
// Builds the shape that joins the collection of the level's surfaces with its search tree.
#include "base_definitions.h"
#include "havok_bsp_shape_owner.h"
#include <new>

// The allocator of the physics library. Its last function here returns a block of size bytes; tag is a number
// for what the block is used for.
class c_havok_block_allocator
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *havok_shape_create_swept_child(long size, long tag) = 0;
};

extern c_shape_owner *g_havok_bsp_shape_owner;

inline c_shape_owner::c_shape_owner(c_havok_reference_counted *collection, long tree_code)
 : c_shape_library_base_a(collection, tree_code), object(collection)
{
 ++collection->reference_count;
}

// Joins the collection with the search tree at +0x1e4 of the structure BSP's tag, and keeps the new shape in
// g_havok_bsp_shape_owner too.
// @retail 0x1c3b20
c_shape_owner *havok_bsp_create_shape_owner(c_havok_reference_counted *collection)
{
 void *block = ((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0x18, 0x22);
 ((c_shape_library_base_a *)block)->flags = 0x18;
 c_shape_owner *owner = new (block) c_shape_owner(collection, *(long *)((byte *)g_loaded_level_section + 0x1e4));
 g_havok_bsp_shape_owner = owner;
 return owner;
}
