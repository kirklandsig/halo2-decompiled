// Checks the direction calculation in vector_angles.h, which several of the game's files share. Uses the same
// angles as the tests of the game's separate direction calculations. cluster_decals.cpp is one of the files that
// share it. A test must include a game file so that the build can find its rounding rules.

#include "../../../src/effects/cluster_decals.cpp"
#include <string.h>
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given) { direction_from_angles(out, given[0], given[1]); }

static void port_test(void) { port_check_directions(port_direct, port_rounded_sines); }
