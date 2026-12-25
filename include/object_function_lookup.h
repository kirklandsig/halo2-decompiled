/* The value of an object's function by its name: one of the values that the object's types give, or a
   function of the object's definition. */

#ifndef OBJECT_FUNCTION_LOOKUP_H
#define OBJECT_FUNCTION_LOOKUP_H

#include "base_definitions.h"

enum
{
	_object_function_one = 0x030005a6,
	_object_function_zero = 0x040005a7,
	_object_has_interpolated_values_bit = 9,
	k_object_random_multiplier = 0x19660d,
	k_object_random_increment = 0x3c6ef35f,
	k_object_random_shift = 16
};

// Scale the high half of the seed to [0, 1] for both random values and periodic offsets.
#define k_object_random_scale 0.000015259021893143654f

/* Gets the value of an object's named function and returns whether it is on. */
bool __stdcall object_find_named_value(long object_index, long name, real *value);

#endif
