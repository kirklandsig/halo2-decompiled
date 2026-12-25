/* The value of an object's function by its name: one of the values that the object's types give, or a
   function of the object's definition. */

#ifndef OBJECT_FUNCTION_LOOKUP_H
#define OBJECT_FUNCTION_LOOKUP_H

#include "base_definitions.h"

/* Gets the value of an object's named function and returns whether it is on. */
bool __stdcall object_find_named_value(long object_index, long name, real *value);

#endif
