// port/compat/console_results/direction_of_a_player.cpp: the direction that a player faces, from two angles
// (src/player_interaction.cpp).

#include "../../../src/player_interaction.cpp"
#include "check.h"
#include "directions.h"
#include "players.h"

/* the unit's controls as the function hands them on: the direction at 0x34 */
byte player_is_walking(long) { return 0; }
void unit_control_state_set_defaults(s_unit_control_input *) {}
void unit_apply_control_state(long, void *control) { port_facing = *(vector3f *)((byte *)control + 0x34); }

static void port_test(void)
{
	s_player_action input;
	int wrong = 0;

	port_players.data = port_player;
	port_objects.data = port_header;
	*(byte **)(port_header + 8) = port_unit;
	((s_player_datum *)port_player)->unit_index = NONE;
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
