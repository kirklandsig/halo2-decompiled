// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object holding a reference to a
// child object and a counted handle, built from its parts or from a
// description.
#include "unknown_1eb350.h"
#include "shape_2de750.h"

struct class_3009b0
{
	char unknown0[0x24];
	long field_24;

	void function_3009b0();
};

struct child_info_2df7d0 : shape_info_2de750
{
	c_havok_reference_counted *child;
	long handle;
};

__forceinline c_shape_reference::c_shape_reference(child_info_2df7d0 const &info)
	: c_shape_reference_base(info), object(info.child)
{
	object->reference_count++;
}

// @retail 0x2df760
c_shape_library_base_a::c_shape_library_base_a(c_havok_reference_counted *arg_0, long arg_1)
	: c_shape_reference(arg_0)
{
	handle = arg_1;
	((class_3009b0 *)arg_1)->function_3009b0();
}

// @retail 0x2df7d0
c_shape_library_base_a::c_shape_library_base_a(child_info_2df7d0 const &info)
	: c_shape_reference(info)
{
	handle = info.handle;
	((class_3009b0 *)handle)->function_3009b0();
}
