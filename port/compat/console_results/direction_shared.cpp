// Check the shared direction calculation in vector_angles.h. Use the same angles as the tests of the individual
// callers.
// @only -O2: without optimization each sine and cosine is rounded before the product.

#include "../../../src/cluster_decals.cpp"
#include <string.h>
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given) { direction_from_angles(out, given[0], given[1]); }

static void port_test(void) { port_check_directions(port_direct); }
