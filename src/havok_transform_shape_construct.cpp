// @flags /O2 /GL-
// Havok (third-party physics library): places a child object by the transform
// in a description.
#include "havok_transform_shape.h"

// Retains a child shape and applies its transform to bounds, reach and ray queries.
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
