// port/compat/console_results/direction_of_fog.cpp: the fog's direction from two angles (src/cluster_sky_fog.cpp).

#include "../../../src/cluster_sky_fog.cpp"
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given) { fog_direction_from_angles(out, (s_fog_angles const *)given); }

static void port_test(void) { port_check_directions(port_direct); }
