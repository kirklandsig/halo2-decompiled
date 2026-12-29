// @flags /O2 /GL-
// This callback copies the first field of a shape description into the
// shape's user value at offset 8.

#include "physlib_shape_user_value_import.h"
#include "shape_user_value.h"

// @retail 0x2fe250
void __cdecl physlib_shape_apply_user_value(c_physlib_shape_user_value *object, long const *user_value)
{
	object->physlib_shape_set_user_value(user_value);
}
