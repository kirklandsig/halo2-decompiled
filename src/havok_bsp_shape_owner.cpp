// @flags /O2 /Ob1 /Gr
// Builds the shape that joins the collection of the level's surfaces with its search tree.
#include "base_definitions.h"
#include "havok_bsp_shape_owner.h"
#include <new>
#include "havok_bsp_surface_shapes.h"

// The allocator returns a block of size bytes. The tag identifies its use.
class c_havok_block_allocator
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *allocate_block(long size, long tag) = 0;
};

// The base already holds one reference to the collection. level_collection owns a second one,
// released by the level tree destructor in havok_bsp_surface_shapes.cpp.
inline c_havok_level_tree_shape::c_havok_level_tree_shape(c_havok_reference_counted *collection, long tree_code)
	: c_havok_tree_shape(collection, tree_code), level_collection(collection)
{
	++collection->reference_count;
}

// Pairs the level's surface collection with the collision tree from the structure BSP.
// g_havok_bsp_shape_owner points to the new shape without taking another reference.
// @retail 0x1c3b20
c_havok_level_tree_shape *havok_bsp_create_shape_owner(c_havok_reference_counted *collection)
{
	void *block = ((c_havok_block_allocator *)g_havok_memory_allocator)->allocate_block(
		sizeof(c_havok_level_tree_shape), k_havok_shape_memory_tag);
	((c_havok_tree_shape *)block)->size_and_flags = sizeof(c_havok_level_tree_shape);
	c_havok_level_tree_shape *owner = new (block) c_havok_level_tree_shape(
		collection, g_loaded_level_section->collision_tree_code);
	g_havok_bsp_shape_owner = owner;
	return owner;
}
