// Checks the free camera's forward vector for a given yaw and pitch against the console's.

#include "../../../src/camera_free_and_orbit.cpp"
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given)
{
	static byte room[sizeof(s_camera_director_state)];
	s_camera_director_state *state = (s_camera_director_state *)room;
	state->yaw = given[0];
	state->pitch = given[1];
	camera_director_get_forward(state, out);
}

static void port_test(void) { port_check_directions(port_direct, port_rounded_sines); }
