/* Object functions drive tints, sounds and effects. A script can override a named value for one object. */

#ifndef OBJECT_FUNCTION_LOOKUP_H
#define OBJECT_FUNCTION_LOOKUP_H

#include "base_definitions.h"

enum
{
	_object_function_one = 0x030005a6,
	_object_function_zero = 0x040005a7,
	_object_may_have_interpolated_values_bit = 9,  /* in rigid_body_flags, set while the object may have script blends */
	k_object_random_multiplier = 0x19660d,
	k_object_random_increment = 0x3c6ef35f,
	k_object_random_shift = 16
};

/* Scale the high half of the seed to [0, 1] for both random values and periodic offsets. */
#define k_object_random_scale 0.000015259021893143654f

/* Requires a live object index. Writes the value and returns whether it is on. Script blends come first,
   then constants (an empty name means one, constant zero is off), type callbacks and the last matching
   definition. Only a missing name lets a variant child ask its parent. An unresolved name gives zero and false. */
bool __stdcall object_find_named_value(long object_index, long name, real *value);

#endif
