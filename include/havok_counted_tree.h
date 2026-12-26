/* Collision shapes share a surface tree. Each shape holds a reference while it uses the tree. */

#ifndef HAVOK_COUNTED_TREE_H
#define HAVOK_COUNTED_TREE_H

class c_havok_counted_tree
{
public:
	/* s_havok_surface_tree continues past the reference count to the query commands. */
	float origin[3];
	float scale;
	char unknown10[0x24 - 0x10];
	long reference_count;

	void havok_tree_add_reference();

	/* Return the tree to the allocator when the last reference goes away. */
	void drop_one_reference();
};

#endif
