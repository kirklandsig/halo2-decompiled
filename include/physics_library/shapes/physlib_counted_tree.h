/* Collision shapes share a surface tree. Each shape holds a reference while it uses the tree. */

#ifndef PHYSLIB_COUNTED_TREE_H
#define PHYSLIB_COUNTED_TREE_H

#include "layout_checks.h"

class c_physlib_counted_tree
{
public:
	/* Box and sphere queries read the origin and scale separately. Ray casts read them as one vector.
	   Both views read the same command stream starting at byte offset 0x30, past the reference count.
	   This is the nodes array in s_physlib_surface_tree and s_physlib_raycast_tree. */
	float origin[3];
	float scale;
	char unknown10[0x20 - 0x10];
	long size; /* Bytes including the header. */
	long reference_count;

	void physlib_tree_add_reference();

	/* Return the tree to the allocator when the last reference goes away. */
	void drop_one_reference();
};
CHECK_OFFSET(c_physlib_counted_tree, size, 0x20);

#endif
