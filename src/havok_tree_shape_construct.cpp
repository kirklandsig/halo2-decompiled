// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object holding a reference to a
// child object and a counted handle, built from its parts or from a
// description.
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

// @retail 0x2df760
c_shape_library_base_a::c_shape_library_base_a(c_havok_reference_counted *arg_0, long arg_1)
	: c_shape_reference(arg_0)
{
	handle = arg_1;
	((c_havok_tree_reference *)arg_1)->havok_tree_add_reference();
}

// @retail 0x2df7d0
c_shape_library_base_a::c_shape_library_base_a(s_havok_tree_shape_description const &info)
	: c_shape_reference(info)
{
	handle = info.handle;
	((c_havok_tree_reference *)handle)->havok_tree_add_reference();
}
