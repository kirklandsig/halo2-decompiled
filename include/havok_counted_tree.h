/* Collision shapes share a surface tree. Each shape holds a reference while it uses the tree. */

#ifndef HAVOK_COUNTED_TREE_H
#define HAVOK_COUNTED_TREE_H

#include "layout_checks.h"

class c_havok_counted_tree
{
public:
	/* Box and sphere queries read the origin and scale separately. Ray casts read them as one vector.
	   Both views read the same command stream starting at byte offset 0x30, past the reference count.
	   This is the nodes array in s_havok_surface_tree and s_havok_raycast_tree. */
	float origin[3];
	float scale;
	char unknown10[0x20 - 0x10];
	long size; /* Bytes including the header. */
	long reference_count;

	void havok_tree_add_reference();

	/* Return the tree to the allocator when the last reference goes away. */
	void drop_one_reference();
};
CHECK_OFFSET(c_havok_counted_tree, size, 0x20);

#endif
