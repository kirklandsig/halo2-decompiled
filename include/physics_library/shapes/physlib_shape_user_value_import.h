/* Shape import copies the user value from the first word of the description into an existing shape. */

#ifndef PHYSLIB_SHAPE_USER_VALUE_IMPORT_H
#define PHYSLIB_SHAPE_USER_VALUE_IMPORT_H

struct c_physlib_shape_user_value;

void __cdecl physlib_shape_apply_user_value(c_physlib_shape_user_value *object, long const *user_value);

#endif
