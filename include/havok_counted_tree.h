/* Collision shapes share a surface tree. Each shape holds a reference while it uses the tree. */

#ifndef HAVOK_COUNTED_TREE_H
#define HAVOK_COUNTED_TREE_H

class c_havok_counted_tree
{
public:
	char unknown0[0x24];
	long reference_count;

	void havok_tree_add_reference();

	/* Return the tree to the allocator when the last reference goes away. */
	void drop_one_reference();
};

#endif
