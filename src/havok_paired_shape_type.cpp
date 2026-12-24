// @flags /O2 /GL-
// A paired shape has its own type descriptor and takes its bounds from the first shape.
// The base query derives its reach in a given direction from the shape bounds.
#include "descriptor_callbacks.h"
#include "paired_shape.h"
#include "shape_bounds_projection.h"
#include "shape_user_value.h"

extern descriptor_callback const g_havok_paired_shape_callback_table[6];
struct s_havok_shape_base_type;
extern s_havok_shape_base_type g_havok_shape_base_type;

struct s_havok_paired_shape_type
{
	c_havok_type_descriptor fields;
};

s_havok_paired_shape_type g_havok_paired_shape_type = {
	c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, g_havok_paired_shape_callback_table, 0xc, 0, 0, 0, 0)
};

// @retail 0x2fe0b0
void *c_pair_shape::v3()
{
    return &g_havok_paired_shape_type;
}

void c_pair_shape::get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const
{
	((c_havok_shape_ray_query const *)first)->bounds(transform, tolerance, out);
}

void *c_shape_query_base::v3()
{
	return ((c_havok_shape_user_value *)this)->havok_shape_get_base_type();
}

float c_shape_query_base::reach(__m128 const &direction) const
{
	return ((c_havok_bounded_shape const *)this)->havok_shape_reach_from_bounds(direction);
}
