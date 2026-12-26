/* Messages shared by the simulation codecs and the session dispatcher. */

#ifndef SIMULATION_MESSAGE_RECORDS_H
#define SIMULATION_MESSAGE_RECORDS_H

#include "network_session_records.h"
#include "simulation_view_records.h"
#include "simulation_remote_machine_view.h"
#include "layout_checks.h"

// The two machines agree on an ID when they establish the view.
CHECK_SIZE(s_simulation_view_establishment, 8);

// Only players known to the sender have keys. The valid mask marks those in the game.
struct s_player_acknowledge_message
{
	dword player_mask;
	dword valid_mask;
	t_player_key keys[MAXIMUM_PLAYERS_PER_SESSION];
};
CHECK_SIZE(s_player_acknowledge_message, 0xc8);

// The client acknowledges the last host tick it applied. Later ticks may still be in its queue.
struct s_synchronous_actions_message
{
	long action_sequence;
	long acknowledged_update;
	bool is_out_of_sync;
	byte unknown09[3];
	dword user_mask; /* User slots with an action. */
	s_player_action actions[MAXIMUM_PLAYERS_PER_MACHINE]; /* The sender and dispatcher copy each action as words in s_simulation_player_state. */
};
CHECK_SIZE(s_synchronous_actions_message, 0x180);

struct s_synchronous_join_message
{
	long starting_update_number;
};
CHECK_SIZE(s_synchronous_join_message, 4);

// A zero size ends the transfer. The offset then gives the total compressed size.
struct s_synchronous_gamestate_message
{
	long offset;
	long size;
	byte payload[1];
};
CHECK_OFFSET(s_synchronous_gamestate_message, payload, 8);

#endif
