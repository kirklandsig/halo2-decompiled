/* The host handles a peer's request to add a player to one of its four local slots. */

#ifndef NETWORK_SESSION_PLAYER_ADD_H
#define NETWORK_SESSION_PLAYER_ADD_H

class c_network_game_session;

/* Return true if a live host handles a remote member's request to add a player to one of its local
   slots, even on refusal. A different occupant loses the slot even if the host refuses the new player.
   remote_index is the link connection index. The host finds the member through its observer channel.
   A refusal goes back only if the member has a channel. */
bool __stdcall network_session_handle_player_add(
	c_network_game_session *session, long remote_index, const void *message_data);

#endif
