/* Looks up the named object values that drive tints, sounds and effects.
   A script can override a value for one object. The k_object_random_ constants turn an object index
   into a number that stays the same for that object. It serves as a random value and as the time
   offset of periodic functions. */

#ifndef OBJECT_FUNCTION_LOOKUP_H
#define OBJECT_FUNCTION_LOOKUP_H

#include "base_definitions.h"

enum
{
	/* The string handles of "one" and "zero", the two named constants that object_find_named_value handles
	   directly. The high byte of a handle is the length of its name (string_handles.h). */
	_object_function_one = 0x030005a6,
	_object_function_zero = 0x040005a7,

	_object_may_have_interpolated_values_bit = 9,  /* in rigid_body_flags, set while the object may have script blends */

	k_object_random_multiplier = 0x19660d,
	k_object_random_increment = 0x3c6ef35f,
	k_object_random_shift = 16
};

/* One step of a random number generator turns an object index into a fixed number for that object. This scales
   its high half to [0, 1] for both random values and periodic offsets. */
#define k_object_random_scale 0.000015259022f

/* Writes the value of an object's named function and returns whether it is on.
   Checks script blends first. A blend supplies a value that a script can change gradually.
   A matching blend counts as on even when its value is zero.
   Next come constants, type callbacks and the functions of the object's definition, in that order.
   An empty name means one. The constant zero is off. The last matching function in the definition wins.
   An object created by its parent's model variant asks its parent only for a name it cannot find.
   An unresolved name gives zero and false. Requires a live object index. */
bool __stdcall object_find_named_value(long object_index, long name, real *value);

#endif
