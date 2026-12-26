/* Shape import copies the user value from the first word of the description into an existing shape. */

#ifndef HAVOK_SHAPE_USER_VALUE_IMPORT_H
#define HAVOK_SHAPE_USER_VALUE_IMPORT_H

struct c_havok_shape_user_value;

void __cdecl havok_shape_apply_user_value(c_havok_shape_user_value *object, long const *user_value);

#endif
