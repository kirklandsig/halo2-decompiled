// @flags /O2 /GL- /GX
// A tree shape holds one reference to its child collection and another to the search tree
// that indexes the children. It can take them separately or from a shape description.
#include "havok_tree_shape.h"
#include "havok_tree_shape_creation.h"

#include "havok_counted_tree.h"

// Restores the user value and retains the collection named by the description.
__forceinline c_shape_reference::c_shape_reference(s_havok_tree_shape_description const &info)
	: c_shape_reference_base(info), child(info.child)
{
	child->reference_count++;
}

// Builds a tree shape and retains both the surface collection and the tree code.
// The level supplies them separately. The user value starts at zero.
// @retail 0x2df760
c_havok_tree_shape::c_havok_tree_shape(c_havok_reference_counted *collection, long tree_code)
	: c_shape_reference(collection)
{
	handle = tree_code;
	tree_reference->havok_tree_add_reference();
}

// Builds a tree shape from a description and retains both the child collection and the tree code.
// The base constructor restores the user value from the description.
// @retail 0x2df7d0
c_havok_tree_shape::c_havok_tree_shape(s_havok_tree_shape_description const &info)
	: c_shape_reference(info)
{
	handle = info.handle;
	tree_reference->havok_tree_add_reference();
}
