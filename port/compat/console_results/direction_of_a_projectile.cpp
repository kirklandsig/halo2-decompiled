// Checks a projectile's wander direction from two angles by comparing each component with the console.

#include "../../../src/projectiles.cpp"
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given)
{
	projectile_aim_direction_from_angles(out, (s_projectile_aim_angles const *)given);
}

static void port_test(void) { port_check_directions(port_direct); }
