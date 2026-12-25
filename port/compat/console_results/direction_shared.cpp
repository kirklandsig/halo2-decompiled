// port/compat/console_results/direction_shared.cpp: a direction from two angles by the shared header
// (include/vector_angles.h).

#include "../../../src/cluster_decals.cpp"
#include <string.h>
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given) { direction_from_angles(out, given[0], given[1]); }

static void port_test(void) { port_check_directions(port_direct); }
