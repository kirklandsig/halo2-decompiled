/* Storage for the two shapes that wrap others at run time: one that places a child in its own coordinate
   frame and a list of children. */

#ifndef CHILD_TRANSFORM_SIZES_H
#define CHILD_TRANSFORM_SIZES_H

#define k_child_transform_block_size 0x50
#define k_child_transform_allocation_tag 0x22

enum
{
	k_physics_shape_list_size = 0x38,
	k_shape_list_allocation_tag = 0x22
};

#endif
