/* The function values of objects that scripts blend. */

#ifndef OBJECT_INTERPOLATED_VALUES_H
#define OBJECT_INTERPOLATED_VALUES_H

#include "base_definitions.h"

/* Gets an object's named value at this moment and its place in the table; false when it has no entry
   there. */
bool __fastcall object_interpolated_value_get(long object_index, long name, real *value, long *index);

/* Starts blending an object's named value to `target` over `frames`, 30 per second. */
void __fastcall object_interpolated_value_start(long object_index, long name, real target, real frames);

#endif
