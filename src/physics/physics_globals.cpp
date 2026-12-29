// @flags /O2 /arch:SSE /Gr
/* The game state stores gravity, water and air densities, the velocity of the surrounding medium
   and the tick when ground adhesion resumes. Each map starts with the default values. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include "physics_globals.h"

#define k_default_gravity 4.1712594f
#define k_default_water_density 1.0f
#define k_default_air_density 0.0011f

s_physics_globals *g_physics_globals;

// Allocates the physics settings in the game state and sets their defaults.
// The medium velocity used by flying vehicles starts at zero. Scripts can change it.
// @retail 0x1eb550
void physics_globals_initialize(void)
{
	s_physics_globals *globals = (s_physics_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_physics_globals));

	globals->gravity = k_default_gravity;
	globals->water_density = k_default_water_density;
	globals->air_density = k_default_air_density;
	globals->ground_adhesion_resume_time = 0;
	g_physics_globals = globals;
	globals->medium_velocity = *g_real_math_zero_vector3d;
}

// Clears the pointer to the physics settings at shutdown. The game state owns the memory.
// @retail 0x1eb5e0
void physics_globals_dispose(void)
{
	g_physics_globals = NULL;
}

// @retail 0x1eb5f0
void physics_globals_reset_for_map(void)
{
	s_physics_globals *reset_settings_block = g_physics_globals;

	reset_settings_block->gravity = k_default_gravity;
	reset_settings_block->water_density = k_default_water_density;
	reset_settings_block->air_density = k_default_air_density;
	reset_settings_block->ground_adhesion_resume_time = 0;
	reset_settings_block->medium_velocity = *g_real_math_zero_vector3d;
}
