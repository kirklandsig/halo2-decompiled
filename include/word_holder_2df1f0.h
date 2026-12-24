#ifndef WORD_HOLDER_2DF1F0_H
#define WORD_HOLDER_2DF1F0_H
// Havok (third-party physics library): a base holding one word at offset 8,
// read out by havok_shape_get_user_value (src/havok_shape_user_value.cpp).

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
