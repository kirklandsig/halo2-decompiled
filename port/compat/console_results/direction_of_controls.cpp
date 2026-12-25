// port/compat/console_results/direction_of_controls.cpp: the direction in a player's controls from two angles, as they
// come over the network (src/simulation_control_packets.cpp).

#include "../../../src/simulation_control_packets.cpp"
#include "check.h"
#include "directions.h"

void unit_control_state_set_defaults(s_unit_control_input *) {}
static void port_direct(vector3f *out, real const *given)
{
	static byte input[0x100], state[0x100];
	memcpy(input, given, 8);
	simulation_control_to_actor_state((s_simulation_control_packet const *)input, (s_unit_control_input *)state);
	memcpy(out, state + 0x34, 12);
}

static void port_test(void) { port_check_directions(port_direct); }
