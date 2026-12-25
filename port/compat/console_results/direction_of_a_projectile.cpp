// port/compat/console_results/direction_of_a_projectile.cpp: the direction of a projectile's aim from two angles
// (src/projectiles.cpp).

#include "../../../src/projectiles.cpp"
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given) { projectile_aim_direction_from_angles(out, (s_projectile_aim_angles const *)given); }

static void port_test(void) { port_check_directions(port_direct); }
