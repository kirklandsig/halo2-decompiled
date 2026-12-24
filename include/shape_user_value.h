// A shape stores its user value at byte offset 8, just after the reference header.
// The getter and setter copy this value between the shape and its description.

#ifndef SHAPE_USER_VALUE_H
#define SHAPE_USER_VALUE_H

struct s_havok_shape_base_type;

struct c_havok_shape_user_value
{
	char unknown0[8];
	long field_8;

	s_havok_shape_base_type *havok_shape_get_base_type();
	void havok_shape_set_user_value(long const *value);
	void havok_shape_get_user_value(long *value) const;
};

#endif
