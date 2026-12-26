/* The table of the 32 object function values that scripts blend, as its setup sees it. */

#ifndef OBJECT_INTERPOLATED_VALUES_SETUP_H
#define OBJECT_INTERPOLATED_VALUES_SETUP_H

#include "base_definitions.h"
#include "object_script_values.h"

// A free entry has NONE in the corresponding slot of table.object_indices.
struct s_object_interpolated_value_globals
{
	s_interpolated_values table;
	bool map_active;
};
CHECK_OFFSET(s_object_interpolated_value_globals, map_active, 0x300);
CHECK_SIZE(s_object_interpolated_value_globals, 0x304);

extern s_object_interpolated_value_globals *g_object_interpolated_values;

/* Allocates the table of 32 blended object values and marks it as not in use. */
void object_interpolated_values_initialize(void);

void object_interpolated_values_dispose(void);

/* Frees all 32 blended object values for a new map and marks the table as in use. */
void object_interpolated_values_open(void);

/* Marks the table of blended object values as not in use when a map ends. */
void object_interpolated_values_close(void);

#endif
