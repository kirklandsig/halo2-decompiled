/* Builds collision shapes for instances of level geometry and for collision models. The tag holds
   the surface collection, its search tree and a wrapper around the tree. */

#ifndef LEVEL_COLLISION_SHAPE_H
#define LEVEL_COLLISION_SHAPE_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The tag supplies the tree code and space to construct all three shapes in place. */
struct s_bsp_shape_storage
{
	byte surfaces[0x40]; /* The collection of the surfaces, c_bsp_surface_collection. */
	byte wrapper[0x10]; /* Makes the tree a single child, c_physlib_child_shape_wrapper. */
	byte tree[0x14]; /* The search tree of the surfaces, c_physics_model_shape_tree. */
	byte unknown64[4];
	void *tree_code;
	byte unknown6c[4];
};
CHECK_OFFSET(s_bsp_shape_storage, wrapper, 0x40);
CHECK_OFFSET(s_bsp_shape_storage, tree, 0x50);
CHECK_OFFSET(s_bsp_shape_storage, tree_code, 0x68);
CHECK_SIZE(s_bsp_shape_storage, 0x70);

/* Builds the collection, tree and wrapper in place. shape_storage is the address of an s_bsp_shape_storage
   with tree_code already set. collision_tree points to an s_bsp3d (structure_geometry.h).
   Leaves storage alone if the BSP has no surfaces. */
void __fastcall collision_bsp_construct_shapes(long shape_storage, void *collision_tree);

#endif
