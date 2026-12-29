// @flags /O2 /Ob1 /Gr
// Builds the shape that joins the collection of the level's surfaces with its search tree.
#include "base_definitions.h"
#include "physics_allocator.h"
#include "physlib_bsp_shape_owner.h"
#include <new>
#include "physlib_bsp_surface_shapes.h"

// Builds the level tree shape from the surface collection and the tree code.
// The base holds one reference to the collection. level_collection owns a second one.
// The level tree destructor in physlib_bsp_surface_shapes.cpp releases the second reference.
inline c_physlib_level_tree_shape::c_physlib_level_tree_shape(c_physlib_reference_counted *collection, long tree_code)
	: c_physlib_tree_shape(collection, tree_code), level_collection(collection)
{
	++collection->reference_count;
}

// Builds the level's tree shape from the surface collection and the collision tree of the structure BSP, and
// returns it. g_physlib_bsp_shape_owner points to the new shape without taking another reference.
// @retail 0x1c3b20
c_physlib_level_tree_shape *physlib_bsp_create_level_tree_shape(c_physlib_reference_counted *collection)
{
	void *block = ((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block(
		sizeof(c_physlib_level_tree_shape), k_physlib_shape_memory_tag);
	((c_physlib_tree_shape *)block)->size_and_flags = sizeof(c_physlib_level_tree_shape);
	c_physlib_level_tree_shape *tree_shape = new (block) c_physlib_level_tree_shape(
		collection, g_loaded_level_section->collision_tree_code);
	g_physlib_bsp_shape_owner = tree_shape;
	return tree_shape;
}
