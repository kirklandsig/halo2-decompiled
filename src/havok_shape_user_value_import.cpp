// @flags /O2 /GL-
// This callback copies the first field of a shape description into the
// shape's user value at offset 8.

#include "havok_shape_user_value_import.h"

struct c_havok_shape_user_value
{
	char reference_header[8];
	long user_value;

	void havok_shape_set_user_value(long const *value);
};

// @retail 0x2fe250
void __cdecl havok_shape_apply_user_value(c_havok_shape_user_value *object, long const *user_value)
{
	object->havok_shape_set_user_value(user_value);
}
