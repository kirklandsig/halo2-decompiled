/* PHYSICS_GLOBALS.H: the globals of entry 25 (guessed layout), initialized by
   1eb550 and read by 211030 */

#ifndef PHYSICS_GLOBALS_H
#define PHYSICS_GLOBALS_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_physics_globals
{
	real unknown0;
	real unknown4;
	real unknown8;
	vector3f vector;
	long unknown18;
};

extern s_physics_globals *g_physics_globals;

/* the world's gravity (the first value of entry 25's globals) */
inline real physics_gravity_get(void)
{
	return g_physics_globals->unknown0;
}

#endif
