/* Scripts can gradually change a named value of an object. Such values drive tints, sounds and effects.
   Each blend holds its final value until cleared or replaced. */

#ifndef OBJECT_INTERPOLATED_VALUES_H
#define OBJECT_INTERPOLATED_VALUES_H

#include "base_definitions.h"

/* Returns true if the table contains this object's named blend and writes its current value and index.
   A missing entry returns false, sets the index to NONE and leaves the value untouched. */
bool __fastcall object_interpolated_value_get(long object_index, long name, real *value, long *blend_index);

/* Blends an existing entry from its current value to target. The duration in frames at 30 frames per
   second is rounded to game ticks, with negative durations treated as zero. A new entry starts at target
   and replaces the oldest blend if the shared table is full.
   Ignores an object index of NONE and names of zero or NONE. */
void __fastcall object_interpolated_value_start(long object_index, long name, real target, real frames);

#endif
