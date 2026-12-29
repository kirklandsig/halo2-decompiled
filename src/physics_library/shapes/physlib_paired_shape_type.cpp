// @flags /O2 /GL-
// A paired shape joins a shape that supplies the bounds with a child shape that is tested inside them.
// It has its own type descriptor, the record from which the physics library creates and exports shapes of a type,
// and takes its bounds from the first shape.
// The file also holds two default methods of c_shape_query_base, the base class of this and other shapes.
// One returns the shared type descriptor. The other derives the reach from the shape bounds.
// The reach is an upper bound on how far a shape extends in a given direction.
#include "descriptor_callbacks.h"
#include "paired_shape.h"
#include "physlib_paired_shape_export.h"
#include "shape_bounds_projection.h"
#include "shape_user_value.h"
#include "physlib_shape_user_value.h"

extern descriptor_callback const g_physlib_paired_shape_callback_table[k_physlib_descriptor_callback_count];

struct s_physlib_paired_shape_type
{
	c_physlib_type_descriptor fields;
};

// Describes the paired shape's type. The zeros mean that it has no name and declares no items or members.
// The size covers the user value and both child pointers. Only the live shape has a reference header.
s_physlib_paired_shape_type g_physlib_paired_shape_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_shape_base_type, g_physlib_paired_shape_callback_table,
		(long)sizeof(s_physlib_paired_shape_description), 0, 0, 0, 0)
};

// Returns the type descriptor shared by all paired shapes.
// @retail 0x2fe0b0
void *c_pair_shape::get_type_descriptor()
{
	return &g_physlib_paired_shape_type;
}

// Ask the first child for the bounds of the pair.
// The pair holds this child by its reference header and queries it through its shape interface.
void c_pair_shape::get_bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const
{
	((c_physlib_shape_ray_query const *)bounding_volume)->bounds(transform, tolerance, out);
}

// Return the type descriptor shared by all shapes.
// It describes the user value in the common shape header.
void *c_shape_query_base::get_type_descriptor()
{
	return ((c_physlib_shape_user_value *)this)->physlib_shape_get_base_type();
}

// Return the greatest dot product of a corner of the shape's local bounding box
// with the requested direction. This gives an upper bound on the shape's reach.
float c_shape_query_base::reach(__m128 const &direction) const
{
	return ((c_physlib_bounded_shape const *)this)->physlib_shape_reach_from_bounds(direction);
}
