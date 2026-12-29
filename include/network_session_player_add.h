/* The host handles a request to add a player to one of the requesting peer's four slots. */

#ifndef NETWORK_SESSION_PLAYER_ADD_H
#define NETWORK_SESSION_PLAYER_ADD_H

class c_network_game_session;

/* As a live host, adds a player to one of a remote member's four slots or refuses the request. Returns true if the
   request was handled, even with a refusal. A different occupant loses the slot even if the host refuses the new player.
   connection_index is the packet link's connection. The host finds the member through its observer channel.
   message_data points to a whole s_network_message_player_add (network_session_messages.h).
   A refusal goes back only if the member has a channel. */
bool __stdcall network_session_handle_player_add(
	c_network_game_session *session, long connection_index, const void *message_data);

#endif
