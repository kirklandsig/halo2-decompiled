/* OBJECT_INTERPOLATED_VALUES_SETUP.H: the globals of entry 29 (g_object_interpolated_values, defined in
   object_interpolated_values_setup.cpp) */

#ifndef OBJECT_INTERPOLATED_VALUES_SETUP_H
#define OBJECT_INTERPOLATED_VALUES_SETUP_H

#include "base_definitions.h"

struct s_object_interpolated_value_globals
{
	byte unknown000[0x280];
	long values[32];
	bool flag;
};

extern s_object_interpolated_value_globals *g_object_interpolated_values;

#endif
