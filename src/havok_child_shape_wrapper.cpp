// @flags /O2 /Gr
#include "unknown_11c920.h"
#include "unknown_1efac0.h"
#include "havok_reference.h"

#include "unknown_1c3b70.h"

// @retail 0x1c5910
c_1c5910::~c_1c5910()
{
	havok_reference_remove(field_c);
}

// @retail 0x1c5970 deleting c_1c5910

void c_1c5910::get_bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const
{
	((shape_ray_2fbb70 const *)field_c)->bounds(transform, tolerance, out);
}
