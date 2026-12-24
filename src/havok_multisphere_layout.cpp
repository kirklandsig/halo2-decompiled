// @flags /O2 /GL-
// Havok (third-party physics library): an accessor that returns a small
// descriptor by value (hidden return pointer).

#include "sphere_set_shape.h"
#include "shape_bounds_projection.h"

typedef descriptor_2fcb50 descriptor_2fc650;

// @retail 0x2fc650
descriptor_2fcb50 c_sphere_set_shape::get_descriptor() const
{
	return descriptor_2fc650(field_c, 0x10, false);
}

float c_sphere_set_shape::reach(__m128 const &direction) const
{
	return ((shape_2df220 const *)this)->function_2df220(direction);
}
