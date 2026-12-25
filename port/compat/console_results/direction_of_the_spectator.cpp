// port/compat/console_results/direction_of_the_spectator.cpp: the direction of the spectator's camera from two angles
// (src/camera_director_and_spectator.cpp).

#include "../../../src/camera_director_and_spectator.cpp"
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given)
{
	static byte room[sizeof(s_observer_state)];
	s_observer_state *observer = (s_observer_state *)room;
	observer->yaw = given[0];
	observer->pitch = given[1];
	camera_spectator_get_forward(observer, out);
}

static void port_test(void) { port_check_directions(port_direct); }
