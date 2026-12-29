// @flags /O2 /GL- /GX
// A tree shape releases its search tree here. The base destructor then releases the child collection.
#include "physlib_tree_shape.h"

#include "physlib_counted_tree.h"

// @retail 0x2df680
c_physlib_tree_shape::~c_physlib_tree_shape()
{
	tree_reference->drop_one_reference();
}
