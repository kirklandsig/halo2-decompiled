/* Scripts can change a named value gradually. Each blend holds its final value until cleared or replaced. */

#ifndef OBJECT_INTERPOLATED_VALUES_H
#define OBJECT_INTERPOLATED_VALUES_H

#include "base_definitions.h"

/* Writes the current value and table index. A missing entry returns false, sets the index to NONE
   and leaves the value untouched. */
bool __fastcall object_interpolated_value_get(long object_index, long name, real *value, long *blend_index);

/* Blends from the current value to target over frames at 30 frames per second. A new name starts at
   target. Negative durations count as zero. A full table loses the oldest blend.
   Ignores an object index of NONE and names of zero or NONE. */
void __fastcall object_interpolated_value_start(long object_index, long name, real target, real frames);

#endif
