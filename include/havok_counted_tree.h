#ifndef HAVOK_COUNTED_TREE_H
#define HAVOK_COUNTED_TREE_H

class c_havok_counted_tree
{
public:
	char unknown0[0x24];
	long reference_count;

	void havok_tree_add_reference();
	void drop_one_reference();
};

#endif
