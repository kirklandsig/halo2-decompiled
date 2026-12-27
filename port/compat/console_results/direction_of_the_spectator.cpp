// Checks the spectator camera's forward vector for a given yaw and pitch against the console's.
// @only -O2: without optimization each sine and cosine is rounded before the product.

#include "../../../src/camera_director_and_spectator.cpp"
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given)
{
	static byte room[sizeof(s_camera_spectator_state)];
	s_camera_spectator_state *spectator = (s_camera_spectator_state *)room;
	spectator->yaw = given[0];
	spectator->pitch = given[1];
	camera_spectator_get_forward(spectator, out);
}

static void port_test(void) { port_check_directions(port_direct); }
