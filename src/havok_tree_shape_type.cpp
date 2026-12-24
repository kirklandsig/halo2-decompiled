// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "unknown_1c3b20.h"
#include "unknown_1efac0.h"
#include <string.h>
#include "tag_shape_tree.h"
#include "shape_bounds_projection.h"
#include "shape_collection_2fbcc0.h"

extern descriptor_callback const g_413394[6];
struct object_480414;
extern object_480414 g_480414;

// The creation description carries the tree code after the child reference.
static s_2d95e0_entry const tree_members[] = {
	{ "code", 0, 18, 0, 2, 8 }
};

struct object_480504
{
	eight_values_2d96c0 fields;
};

object_480504 g_480504 = {
	// the parent verified at 0x378f70
	eight_values_2d96c0(0, (long)&g_480414, g_413394, 12, 0, 0, (long)tree_members, 1)
};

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

unsigned int c_shape_owner::v1(char *buffer, unsigned int size)
{
	return ((c_a *)this)->c_a::v1(buffer, size);
}

void c_shape_owner::v2(char const *name)
{
	((c_a *)this)->c_a::v2(name);
}

float c_shape_owner::reach(__m128 const &direction) const
{
	return ((shape_2df220 const *)this)->function_2df220(direction);
}

result_2df6e0 c_shape_owner::cast_ray(void const *ray, void *output)
{
	return function_2df6e0(ray, output);
}

void c_shape_owner::collect_hits(s_244980_ray const *ray, s_244980_output *output, c_244c10 *callback)
{
	function_2df720(ray, output, callback);
}
