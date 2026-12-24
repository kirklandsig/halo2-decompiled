// @flags /O2 /arch:SSE /Gr
/* The physics settings of the world: gravity, the densities of water and air, the velocity of the medium and
   the time of the ground adhesion. They are kept in the game state and get their default values for each
   map. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include "physics_globals.h"

s_physics_globals *g_physics_globals;

// Allocates the settings in the game state and sets the default values.
// @retail 0x1eb550
void physics_globals_initialize(void)
{
	s_physics_globals *data = (s_physics_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_physics_globals));

	data->gravity = 4.1712594f;
	data->water_density = 1.0f;
	data->air_density = 0.0011f;
	data->ground_adhesion_resume_time = 0;
	g_physics_globals = data;
	data->vector = *g_real_math_zero_vector3d;
}

// Forgets the settings at shutdown; their memory belongs to the game state.
// @retail 0x1eb5e0
void physics_globals_dispose(void)
{
	g_physics_globals = 0;
}

// Sets the default values again for a new map.
// @retail 0x1eb5f0
void physics_globals_reset_for_map(void)
{
	s_physics_globals *reset_settings_block = g_physics_globals;

	reset_settings_block->gravity = 4.1712594f;
	reset_settings_block->water_density = 1.0f;
	reset_settings_block->air_density = 0.0011f;
	reset_settings_block->ground_adhesion_resume_time = 0;
	reset_settings_block->vector = *g_real_math_zero_vector3d;
}
