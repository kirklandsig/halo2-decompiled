/* Gravity, air and water properties and the game tick when characters can stick to the ground again. */

#ifndef PHYSICS_GLOBALS_H
#define PHYSICS_GLOBALS_H

#include "base_definitions.h"
#include "real_math_types.h"

/* The game state owns these settings. Map startup and the physics reset script restore the defaults. */
struct s_physics_globals
{
	real gravity; /* World units per second squared, positive downward. */
	real water_density; /* Both densities are relative to water at its default density of 1. */
	real air_density;
	vector3f medium_velocity; /* Flying vehicles measure their speed relative to this velocity, in world units per second. */
	long ground_adhesion_resume_time; /* Game tick set by script, up to five seconds ahead. */
};

extern s_physics_globals *g_physics_globals;

inline real physics_gravity_get(void)
{
	return g_physics_globals->gravity;
}

/* Allocates the settings in the game state and sets the default values. */
void physics_globals_initialize(void);

/* Forgets the settings at shutdown. Their memory belongs to the game state. */
void physics_globals_dispose(void);

/* Sets the default values again for a new map. */
void physics_globals_reset_for_map(void);

#endif
