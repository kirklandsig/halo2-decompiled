/* Messages that establish a simulation view over an existing connection and run a synchronous game.
   The host sends player actions with each tick update. The running flag stays on the host, so the updates
   do not advance the client's game. The host's tick message,
   s_synchronous_update_message, is defined in simulation_message_codecs.cpp, which decodes the messages.
   c_session_message_dispatcher acts on them. */

#ifndef SIMULATION_MESSAGE_RECORDS_H
#define SIMULATION_MESSAGE_RECORDS_H

#include "network_session_records.h"
#include "simulation_view_records.h"
#include "simulation_remote_machine_view.h"
#include "layout_checks.h"

// This message is declared in simulation_remote_machine_view.h. The two machines agree on its ID when they establish the
// view.
CHECK_SIZE(s_simulation_view_establishment, 8);

// A client tells the host which players it knows. Only the slots in player_mask have keys. in_game_mask marks the players who
// have not left the game.
struct s_player_acknowledge_message
{
	dword player_mask;
	dword in_game_mask;
	t_player_key keys[MAXIMUM_PLAYERS_PER_SESSION];
};
CHECK_SIZE(s_player_acknowledge_message, 0xc8);

// A client sends the actions of its users and acknowledges the last host tick it applied. Later ticks may still be in its
// queue.
struct s_synchronous_actions_message
{
	long action_sequence;
	long acknowledged_update;
	bool is_out_of_sync;
	byte unknown09[3];
	dword user_mask; /* User slots with an action. */
	/* The sender copies each action as words. The dispatcher passes the array on as s_simulation_player_state records. */
	s_player_action actions[MAXIMUM_PLAYERS_PER_MACHINE];
};
CHECK_SIZE(s_synchronous_actions_message, 0x180);

// Before the saved game, the host tells a joining client which tick follows it.
struct s_synchronous_join_message
{
	long starting_update_number;
};
CHECK_SIZE(s_synchronous_join_message, 4);

// A piece of the compressed saved game for a joining client, with its place in the whole and its size in bytes. A zero
// size ends the transfer. The offset then gives the total compressed size.
struct s_synchronous_gamestate_message
{
	long offset;
	long size;
	byte payload[1];
};
CHECK_OFFSET(s_synchronous_gamestate_message, payload, 8);

#endif
