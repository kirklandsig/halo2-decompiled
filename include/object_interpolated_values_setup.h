/* The table of the 32 object function values that scripts blend, as its setup sees it. */

#ifndef OBJECT_INTERPOLATED_VALUES_SETUP_H
#define OBJECT_INTERPOLATED_VALUES_SETUP_H

#include "base_definitions.h"

/* The entries come first (s_interpolated_values in object_interpolated_values.cpp); values holds the object
   of each entry, NONE for a free one. flag is set while a map is loaded. */
struct s_object_interpolated_value_globals
{
	byte unknown000[0x280];
	long values[32];
	bool flag;
};

extern s_object_interpolated_value_globals *g_object_interpolated_values;

#endif
