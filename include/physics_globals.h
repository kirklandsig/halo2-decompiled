/* PHYSICS_GLOBALS.H: the globals of entry 25 (guessed layout), initialized by
   1eb550 and read by 211030 */

#ifndef PHYSICS_GLOBALS_H
#define PHYSICS_GLOBALS_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_physics_globals
{
	real gravity;
	real water_density;
	real air_density;
	vector3f vector;
	long ground_adhesion_resume_time;
};

extern s_physics_globals *g_physics_globals;

/* the world's gravity (the first value of entry 25's globals) */
inline real physics_gravity_get(void)
{
	return g_physics_globals->gravity;
}

#endif
