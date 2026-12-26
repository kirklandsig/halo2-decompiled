// @flags /O2 /GL-
// A transform shape supplies its description and delegates bounds queries to its child.

#include "havok_shape_extents.h"

struct c_havok_shape_user_value
{
	char reference_header[8];
	long user_value;

	void havok_shape_get_user_value(long *value) const;
};

struct s_havok_transform_shape_values
{
	long user_value;
	long wrapped_target;
	char field_8[8];
	__m128 rotation_x;
	__m128 rotation_y;
	__m128 rotation_z;
	__m128 translation;
};

class c_havok_bounded_child
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void slot5() = 0;
	virtual void slot6(s_extent_transform const *transform, long tolerance, long bounds) = 0;
};

class c_havok_transform_shape_view
{
public:
	char field_0[0xc];
	c_havok_bounded_child *target;
	__m128 rotation_x;
	__m128 rotation_y;
	__m128 rotation_z;
	__m128 translation;

	void havok_transform_shape_get_description(s_havok_transform_shape_values *out) const;
	void havok_transform_shape_get_bounds(s_extent_transform const *transform, long tolerance, long bounds);
};

// @retail 0x2de810
void c_havok_transform_shape_view::havok_transform_shape_get_description(s_havok_transform_shape_values *out) const
{
	((c_havok_shape_user_value const *)this)->havok_shape_get_user_value(&out->user_value);
	out->wrapped_target = (long)target;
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
	target->slot6(&combined, tolerance, bounds);
}
