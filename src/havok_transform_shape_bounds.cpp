// @flags /O2 /GL-
// Havok (third-party physics library): copying an object's description
// out, and passing a call on with the object's transform applied first.
#include "havok_shape_extents.h"

struct c_havok_shape_user_value
{
	char unknown0[8];
	long field_8;

	void havok_shape_get_user_value(long *value) const;
};

struct s_havok_transform_shape_values
{
	long field_0;
	long field_4;
	char field_8[8];
	__m128 field_10;
	__m128 field_20;
	__m128 field_30;
	__m128 field_40;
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
	virtual void slot6(s_extent_transform const *transform, long arg_1, long arg_2) = 0;
};

class c_havok_transform_shape_view
{
public:
	char field_0[0xc];
	c_havok_bounded_child *target;
	__m128 field_10;
	__m128 field_20;
	__m128 field_30;
	__m128 field_40;

	void havok_transform_shape_get_description(s_havok_transform_shape_values *out) const;
	void havok_transform_shape_get_bounds(s_extent_transform const *transform, long arg_1, long arg_2);
};

// Copies the user value, child and transform of a transformed shape into a description.
// @retail 0x2de810
void c_havok_transform_shape_view::havok_transform_shape_get_description(s_havok_transform_shape_values *out) const
{
	((c_havok_shape_user_value const *)this)->havok_shape_get_user_value(&out->field_0);
	out->field_4 = (long)target;
	out->field_10 = field_10;
	out->field_20 = field_20;
	out->field_30 = field_30;
	out->field_40 = field_40;
}

// Combines the given transform with its own and asks the child for its bounds under the result.
// @retail 0x2de850
void c_havok_transform_shape_view::havok_transform_shape_get_bounds(s_extent_transform const *transform, long arg_1, long arg_2)
{
	s_extent_transform combined;
	combined.compose(transform, (s_extent_transform const *)&field_10);
	target->slot6(&combined, arg_1, arg_2);
}
