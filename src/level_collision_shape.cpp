// @flags /O2 /Gr

#include "base_definitions.h"
#include "havok_reference.h"
#include "counted_shape_collection.h"
#include "havok_bsp_rigid_body.h"
#include "tag_shape_tree.h"
#include <new>
#include "level_collision_shape.h"

enum
{
	k_tag_shape_reference_count = 0x80
};

typedef s_count_owner s_havok_bsp_shape_source;

/* The three shapes that collision_bsp_construct_shapes builds: the collection of the BSP's surfaces, the
   search tree over that collection, and a wrapper around the tree. Each starts with a reference count of
   0x80. Constructing the wrapper raises the tree's count to 0x81. */
typedef c_count_interface c_bsp_surface_collection;

typedef c_physics_model_shape_tree c_bsp_shape_tree;

class c_collision_bsp_tree_wrapper : public c_havok_child_shape_wrapper
{
public:
	c_collision_bsp_tree_wrapper(c_bsp_shape_tree *child) : c_havok_child_shape_wrapper((c_havok_reference_counted *)child)
	{
		reference_count = k_tag_shape_reference_count;
	}
};

__declspec(noinline) void collision_bsp_construct_shapes(long shape_storage, void *block);

/* For a BSP with surfaces, the 0x70-byte storage holds the collection at 0, wrapper at 0x40, tree at 0x50 and tree code address at 0x68. */
// @retail 0x246c60
void collision_bsp_construct_shapes(long shape_storage, void *block)
{
	s_havok_bsp_shape_source *source = (s_havok_bsp_shape_source *)block;
	byte *storage = (byte *)shape_storage;

	if (source->count > 0)
	{
		void *tree_code = *(void **)(storage + 0x68);

		new (storage) c_bsp_surface_collection(source);
		new (storage + 0x50) c_bsp_shape_tree(storage, tree_code);
		new (storage + 0x40) c_collision_bsp_tree_wrapper((c_bsp_shape_tree *)(storage + 0x50));
	}
}
