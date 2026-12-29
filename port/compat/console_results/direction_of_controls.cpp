// Convert a network control packet to a unit's controls. Check the target direction derived from the transmitted
// angles.

#include "../../../src/network/simulation/simulation_control_packets.cpp"
#include "check.h"
#include "directions.h"

void unit_control_state_set_defaults(s_unit_control_input *) {}
static void port_direct(vector3f *out, real const *given)
{
	static s_simulation_control_packet input;
	static s_unit_control_input state;

	input.facing_yaw = given[0];
	input.facing_pitch = given[1];
	simulation_control_to_actor_state(&input, &state);
	*out = state.target_direction;
}

static void port_test(void) { port_check_directions(port_direct); }
