// Apply a player's action and capture the controls sent to the unit. Check the direction derived from yaw and
// pitch.

#include "../../../src/player_interaction.cpp"
#include "check.h"
#include "directions.h"
#include "players.h"

byte player_is_walking(long) { return 0; }
void unit_control_state_set_defaults(s_unit_control_input *) {}
void unit_apply_control_state(long, void *control)
{
	port_facing = ((s_unit_control_input *)control)->target_direction;
}

/* Apply one action and return the direction captured by unit_apply_control_state. */
static void port_direct(vector3f *out, real const *given)
{
	s_player_action input = {};

	input.facing_yaw = given[0];
	input.facing_pitch = given[1];
	player_apply_unit_controls(0, 0, &input);
	*out = port_facing;
}

static void port_test(void)
{
	port_players.data = port_player;
	port_objects.data = port_header;
	((s_object_header_datum *)port_header)->object = (s_object_common_datum *)port_unit;
	((s_player_datum *)port_player)->unit_index = NONE; /* Skip the seat's transformation of the facing vector. */
	port_check_directions(port_direct, "the direction a player faces");
}
