// @flags /O2 /GL- /GX
// A tree shape holds one reference to its child collection and another to the search tree
// that indexes the children. It can take them separately or from a shape description.
#include "havok_tree_shape.h"
#include "havok_shape_base.h"

struct c_havok_tree_reference
{
	char unknown0[0x24];
	long field_24;

	void havok_tree_add_reference();
};

struct s_havok_tree_shape_description : s_havok_shape_description_header
{
	c_havok_reference_counted *child;
	long handle;
};

__forceinline c_shape_reference::c_shape_reference(s_havok_tree_shape_description const &info)
	: c_shape_reference_base(info), object(info.child)
{
	object->reference_count++;
}

// The level supplies its surface collection and tree code separately. The user value starts at zero.
// @retail 0x2df760
c_shape_library_base_a::c_shape_library_base_a(c_havok_reference_counted *collection, long tree_code)
	: c_shape_reference(collection)
{
	handle = tree_code;
	((c_havok_tree_reference *)tree_code)->havok_tree_add_reference();
}

// The base constructor also restores the user value from the description.
// @retail 0x2df7d0
c_shape_library_base_a::c_shape_library_base_a(s_havok_tree_shape_description const &info)
	: c_shape_reference(info)
{
	handle = info.handle;
	((c_havok_tree_reference *)handle)->havok_tree_add_reference();
}
