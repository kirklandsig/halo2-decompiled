/* Two physics shapes with only what it takes to construct them: a child placed by a transform and a list of shapes.
   Body assembly and sweeps construct them in blocks that they allocate themselves. */

#ifndef CHILD_TRANSFORM_PLACEMENT_H
#define CHILD_TRANSFORM_PLACEMENT_H

#include "physlib_components.h"
#include "physlib_reference.h"
#include "child_transform_sizes.h"
#include "layout_checks.h"

/* This view of c_child_transform in child_transform.h has the placement as an s_physlib_pose to match the original's
   code. Each #define declares the view under the original class name, so callers use that name.
   Include this header in place of the full class declarations. */
#define c_child_transform_placement_view c_child_transform
struct c_child_transform_placement_view : c_physlib_reference_counted
{
	dword user_value;
	c_physlib_reference_counted *child;
	s_physlib_pose transform;
	c_child_transform_placement_view(c_physlib_reference_counted *child_shape);
};
#undef c_child_transform_placement_view
CHECK_OFFSET(c_child_transform, child, 0xc);
CHECK_SIZE(c_child_transform, k_child_transform_block_size);

/* This view of c_physics_shape_list in physics_shape_list.h has only the constructor to match the original's code. */
#define c_physics_shape_list_placement_view c_physics_shape_list
class c_physics_shape_list_placement_view
{
public:
	c_physics_shape_list_placement_view(c_physlib_reference_counted **shapes, long count);
};
#undef c_physics_shape_list_placement_view

#endif
