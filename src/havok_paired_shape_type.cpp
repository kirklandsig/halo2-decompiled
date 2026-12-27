// @flags /O2 /GL-
// A paired shape has its own type descriptor and takes its bounds from the first shape.
// The base query derives its reach in a given direction from the shape bounds.
#include "descriptor_callbacks.h"
#include "paired_shape.h"
#include "havok_paired_shape_export.h"
#include "shape_bounds_projection.h"
#include "shape_user_value.h"
#include "havok_shape_user_value.h"

extern descriptor_callback const g_havok_paired_shape_callback_table[k_havok_descriptor_callback_count];

struct s_havok_paired_shape_type
{
	c_havok_type_descriptor fields;
};

// The size covers the user value and both child pointers. Only the live shape has a reference header.
s_havok_paired_shape_type g_havok_paired_shape_type = {
	c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, g_havok_paired_shape_callback_table,
		(long)sizeof(s_havok_paired_shape_description), 0, 0, 0, 0)
};

// @retail 0x2fe0b0
void *c_pair_shape::get_type_descriptor()
{
	return &g_havok_paired_shape_type;
}

// Ask the first child for the bounds of the pair.
// The pair holds this child by its reference header and queries it through its shape interface.
void c_pair_shape::get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const
{
	((c_havok_shape_ray_query const *)bounding_volume)->bounds(transform, tolerance, out);
}

// Return the type descriptor shared by all shapes.
// It describes the user value in the common shape header.
void *c_shape_query_base::get_type_descriptor()
{
	return ((c_havok_shape_user_value *)this)->havok_shape_get_base_type();
}

// Return the greatest dot product of a corner of the shape's local bounding box
// with the requested direction. This gives an upper bound on the shape's reach.
float c_shape_query_base::reach(__m128 const &direction) const
{
	return ((c_havok_bounded_shape const *)this)->havok_shape_reach_from_bounds(direction);
}
