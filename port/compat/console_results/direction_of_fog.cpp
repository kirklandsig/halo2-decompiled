// Check the direction of fog given two angles. Compare each component with the console.

#include "../../../src/rendering/cluster_sky_fog.cpp"
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given)
{
	fog_direction_from_angles(out, (s_angle_pair const *)given);
}

static void port_test(void) { port_check_directions(port_direct, port_rounded_sines); }
