/* This callback copies the first field of a shape description into the shape's user value at offset 8. */

#ifndef HAVOK_SHAPE_USER_VALUE_IMPORT_H
#define HAVOK_SHAPE_USER_VALUE_IMPORT_H

struct c_havok_shape_user_value;

void __cdecl havok_shape_apply_user_value(c_havok_shape_user_value *object, long const *value);

#endif
