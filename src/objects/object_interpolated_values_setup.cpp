// @flags /O2 /Gr
/* The setup of the table of blended object values: its callbacks for the start and end of the game and of a
   map, which g_game_subsystem_callback_table lists. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "object_interpolated_values_setup.h"

s_object_interpolated_value_globals *g_object_interpolated_values;

// Allocates the table of 32 blended object values and marks it as not in use.
// @retail 0x10a980
void object_interpolated_values_initialize(void)
{
	g_object_interpolated_values = (s_object_interpolated_value_globals *)game_state_reserve_block(
		"unknown", "unknown", sizeof(s_object_interpolated_value_globals));
	g_object_interpolated_values->map_active = false;
}

// @retail 0x10a9d0
void object_interpolated_values_dispose(void)
{
	g_object_interpolated_values = 0;
}

// Frees all 32 blended object values for a new map and marks the table as in use.
// @retail 0x10a9e0
void object_interpolated_values_open(void)
{
	for (long i = 0; i < k_object_interpolated_value_count; i++)
	{
		g_object_interpolated_values->table.object_indices[i] = NONE;
	}
	g_object_interpolated_values->map_active = true;
}

// Marks the table of blended object values as not in use when a map ends.
// @retail 0x10aab0
void object_interpolated_values_close(void)
{
	g_object_interpolated_values->map_active = false;
}
