/* The game state reserves one table of scripted blends shared by all objects in the map. */

#ifndef OBJECT_INTERPOLATED_VALUES_SETUP_H
#define OBJECT_INTERPOLATED_VALUES_SETUP_H

#include "base_definitions.h"
#include "object_script_values.h"

/* Each entry blends one object's function value, a named number that drives tints, sounds and effects.
   A finished blend holds its final value. NONE in table.object_indices marks a free entry. */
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

/* Drops the pointer to the table. The game state owns its storage. */
void object_interpolated_values_dispose(void);

/* Marks every slot free and opens the table for the new map. */
void object_interpolated_values_open(void);

/* Marks the table of blended object values as not in use when a map ends. */
void object_interpolated_values_close(void);

#endif
