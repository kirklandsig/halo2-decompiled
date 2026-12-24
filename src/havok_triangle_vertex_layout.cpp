// @flags /O2 /GL-
// Havok (third-party physics library): an accessor that returns a small
// descriptor by value (hidden return pointer).

#include "triangle_shape.h"

// @retail 0x2fcb50
descriptor_2fcb50 c_triangle_shape::get_descriptor() const
{
	return descriptor_2fcb50(3, 0x10, true);
}
