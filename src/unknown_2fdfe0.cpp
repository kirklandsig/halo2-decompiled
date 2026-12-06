// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "tag_shape_tree.h"
#include "shape_bounds_projection.h"
#include "shape_collection_2fbcc0.h"

extern descriptor_callback const g_413394[6];

struct object_480504
{
	registered_descriptor fields;
};

object_480504 g_480504 = { g_413394 };

// @retail 0x2fdfe0
void *c_1ea9b0::v3()
{
    return &g_480504;
}

void c_1ea9b0::get_bounds(transform_2df220 const &transform, float tolerance, bounds_2df220 &bounds) const
{
	((shape_ray_2fbb70 const *)child)->bounds(&transform, tolerance, (bounds_2fbcc0 *)&bounds);
}

float c_1ea9b0::reach(__m128 const &direction) const
{
	return ((shape_2df220 const *)this)->function_2df220(direction);
}

result_2df6e0 c_1ea9b0::cast_ray(void const *ray, void *output)
{
	return ((c_shape_library_base_a *)this)->function_2df6e0(ray, output);
}

void c_1ea9b0::collect_hits(s_244980_ray const *ray, s_244980_output *output, c_244c10 *callback)
{
	((c_shape_library_base_a *)this)->function_2df720(ray, output, callback);
}
