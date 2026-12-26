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

static void port_test(void)
{
	s_player_action input;
	int wrong = 0;

	port_players.data = port_player;
	port_objects.data = port_header;
	*(byte **)(port_header + 8) = port_unit;
	((s_player_datum *)port_player)->unit_index = NONE; /* Skip the seat's transformation of the facing vector. */

	for (int i = 0; i < 6; i++)
	{
		memset(&input, 0, sizeof(input));
		memcpy(&input.facing_yaw, port_aims[i], 8);
		player_apply_action_to_unit(0, 0, &input);
		wrong += memcmp(&port_facing, &port_aims[i][2], 12) != 0;
	}
	printf("%d of 6 directions otherwise than the console's\n", wrong);
	port_check(!wrong, "the direction a player faces");
}
