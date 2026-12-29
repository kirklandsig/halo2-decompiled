// Checks the direction in which the aim point of a projectile's guidance wanders, computed from two angles.
// Compares each component with the console.

#include "../../../src/weapons/projectiles.cpp"
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given)
{
	projectile_aim_direction_from_angles(out, (s_projectile_aim_angles const *)given);
}

static void port_test(void) { port_check_directions(port_direct); }
