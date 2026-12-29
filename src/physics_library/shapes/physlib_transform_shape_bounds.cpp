// @flags /O2 /GL-
// A transform shape supplies its description and delegates bounds queries to its child.

#include "physlib_transform_type_get_description.h"
#include "physlib_shape_extents.h"
#include "shape_user_value.h"

class c_physlib_bounded_child
{
public:
	virtual void destroy() = 0;
	virtual void copy_name() = 0;
	virtual void set_name() = 0;
	virtual void get_type_descriptor() = 0;
	virtual void add_referenced_object() = 0;
	virtual void shape_kind() = 0;
	virtual void get_bounds(s_extent_transform const *transform, long tolerance, long bounds) = 0;
};

// Copies the user value, child address and placement to out without retaining the child.
// @retail 0x2de810
void c_physlib_transform_shape_view::physlib_transform_shape_get_description(s_physlib_transform_shape_values *out) const
{
	// The shape base supplies the user value shared by all descriptions.
	((c_physlib_shape_user_value const *)this)->physlib_shape_get_user_value(&out->user_value);
	out->child = (long)child;
	out->rotation_x = rotation_x;
	out->rotation_y = rotation_y;
	out->rotation_z = rotation_z;
	out->translation = translation;
}

// Apply the child's placement first, then the caller's transform, before computing the bounds.
// @retail 0x2de850
void c_physlib_transform_shape_view::physlib_transform_shape_get_bounds(s_extent_transform const *transform, long tolerance, long bounds)
{
	s_extent_transform combined;
	// The three axes and translation form one transform starting at rotation_x.
	combined.compose(transform, (s_extent_transform const *)&rotation_x);
	// The call passes the bits of the tolerance and the address of the output box as words.
	child->get_bounds(&combined, tolerance, bounds);
}
