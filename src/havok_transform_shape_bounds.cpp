// @flags /O2 /GL-
// A transform shape supplies its description and delegates bounds queries to its child.

#include "havok_transform_type_get_description.h"
#include "havok_shape_extents.h"
#include "shape_user_value.h"

class c_havok_bounded_child
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void slot5() = 0;
	virtual void get_bounds(s_extent_transform const *transform, long tolerance, long bounds) = 0;
};

// @retail 0x2de810
void c_havok_transform_shape_view::havok_transform_shape_get_description(s_havok_transform_shape_values *out) const
{
	((c_havok_shape_user_value const *)this)->havok_shape_get_user_value(&out->user_value);
	out->child = (long)child;
	out->rotation_x = rotation_x;
	out->rotation_y = rotation_y;
	out->rotation_z = rotation_z;
	out->translation = translation;
}

// Apply the child's placement first, then the caller's transform, before computing the bounds.
// @retail 0x2de850
void c_havok_transform_shape_view::havok_transform_shape_get_bounds(s_extent_transform const *transform, long tolerance, long bounds)
{
	s_extent_transform combined;
	combined.compose(transform, (s_extent_transform const *)&rotation_x);
	child->get_bounds(&combined, tolerance, bounds);
}
