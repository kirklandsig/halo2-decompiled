// @flags /O2 /Gr

/* Builds a collision BSP's surface collection, search tree and wrapper in the tag's own storage.
   Collision models and instances of level geometry use the same construction. */

#include "structure_geometry.h"
#include "base_definitions.h"
#include "layout_checks.h"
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

// The collection and the tree start with the tag's reference count. The wrapper adds one reference to the tree.
typedef c_physics_model_shape_tree c_bsp_shape_tree;

class c_collision_bsp_tree_wrapper : public c_havok_child_shape_wrapper
{
public:
	c_collision_bsp_tree_wrapper(c_bsp_shape_tree *child) : c_havok_child_shape_wrapper((c_havok_reference_counted *)child)
	{
		reference_count = k_tag_shape_reference_count;
	}
};

// Construct the collision shapes for one BSP. The original calls this function out of line.
__declspec(noinline) void collision_bsp_construct_shapes(long shape_storage, void *collision_bsp);

// The three shapes fit their places in the tag's storage.
CHECK_LAYOUT(sizeof(c_bsp_surface_collection) <= sizeof(((s_bsp_shape_storage *)0)->surfaces));
CHECK_LAYOUT(sizeof(c_collision_bsp_tree_wrapper) == sizeof(((s_bsp_shape_storage *)0)->wrapper));
CHECK_LAYOUT(sizeof(c_bsp_shape_tree) == sizeof(((s_bsp_shape_storage *)0)->tree));

// Builds the surface collection, tree and wrapper in the tag's storage if the BSP has surfaces.
// @retail 0x246c60
void collision_bsp_construct_shapes(long shape_storage, void *collision_bsp)
{
	s_bsp3d *source = (s_bsp3d *)collision_bsp;
	s_bsp_shape_storage *storage = (s_bsp_shape_storage *)shape_storage;

	if (source->surface_count > 0)
	{
		void *tree_code = storage->tree_code;

		new (storage->surfaces) c_bsp_surface_collection(source);
		new (storage->tree) c_bsp_shape_tree(storage->surfaces, tree_code);
		new (storage->wrapper) c_collision_bsp_tree_wrapper((c_bsp_shape_tree *)storage->tree);
	}
}
