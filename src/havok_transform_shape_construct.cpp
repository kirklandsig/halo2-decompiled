// @flags /O2 /GL-
// A transform shape copies its placement from the description and retains the child for later queries.

#include "havok_transform_shape.h"
#include "havok_shape_method_bodies.h"

// @retail 0x2dec70
c_havok_transform_shape::c_havok_transform_shape(s_havok_transform_shape_input const &info) : c_havok_shape_base(info)
{
	transform[0] = info.transform[0];
	transform[1] = info.transform[1];
	transform[2] = info.transform[2];
	transform[3] = info.transform[3];
	child = info.child;
	child->reference_count++;
}

DEFINE_HAVOK_TRANSFORM_SHAPE_METHODS(c_havok_transform_shape)
