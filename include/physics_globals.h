/* The physics settings of the world, such as gravity (src/physics_globals.cpp). Scripts can change them. */

#ifndef PHYSICS_GLOBALS_H
#define PHYSICS_GLOBALS_H

#include "base_definitions.h"
#include "real_math_types.h"

/* gravity is in world units per second squared, and the densities are relative to water. vector is the
   velocity of the medium, which a script can set. ground_adhesion_resume_time is a game time in ticks, which
   a script sets up to 5 seconds ahead. */
struct s_physics_globals
{
	real gravity;
	real water_density;
	real air_density;
	vector3f vector;
	long ground_adhesion_resume_time;
};

extern s_physics_globals *g_physics_globals;

/* the world's gravity, positive for downward */
inline real physics_gravity_get(void)
{
	return g_physics_globals->gravity;
}

/* Allocates the settings in the game state and sets the default values. */
void physics_globals_initialize(void);

/* Forgets the settings at shutdown; their memory belongs to the game state. */
void physics_globals_dispose(void);

/* Sets the default values again for a new map. */
void physics_globals_reset_for_map(void);

#endif
