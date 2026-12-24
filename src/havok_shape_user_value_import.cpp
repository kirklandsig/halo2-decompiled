// @flags /O2 /GL-
// Havok (third-party physics library): setting an object's value at +8, as
// a free function.

struct c_havok_shape_user_value
{
	char unknown0[8];
	long field_8;

	void havok_shape_set_user_value(long const *value);
};

// Sets the shape user value from the first field of its description.
// @retail 0x2fe250
void __cdecl havok_shape_apply_user_value(c_havok_shape_user_value *object, long const *value)
{
	object->havok_shape_set_user_value(value);
}
