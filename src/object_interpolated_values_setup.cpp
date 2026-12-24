// @flags /O2 /Gr
/* OBJECT_INTERPOLATED_VALUES_SETUP.CPP: the lifecycle callbacks of entry 29 */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "object_interpolated_values_setup.h"

s_object_interpolated_value_globals *g_5107f4;

// Allocates the table of 32 blended object values and marks it as not in use.
// @retail 0x10a980
void object_interpolated_values_initialize(void)
{
	g_5107f4 = (s_object_interpolated_value_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_object_interpolated_value_globals));
	g_5107f4->flag = false;
}

// Forgets the table of blended object values.
// @retail 0x10a9d0
void object_interpolated_values_dispose(void)
{
	g_5107f4 = 0;
}

// Frees all 32 blended object values for a new map and marks the table as in use.
// @retail 0x10a9e0
void object_interpolated_values_open(void)
{
	for (long i = 0; i < 32; i++)
	{
		g_5107f4->values[i] = NONE;
	}
	g_5107f4->flag = true;
}

// Marks the table of blended object values as not in use when a map ends.
// @retail 0x10aab0
void object_interpolated_values_close(void)
{
	g_5107f4->flag = false;
}
