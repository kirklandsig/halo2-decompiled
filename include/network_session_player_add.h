/* The host handles a peer's request to add a player to one of its four local slots. */

#ifndef NETWORK_SESSION_PLAYER_ADD_H
#define NETWORK_SESSION_PLAYER_ADD_H

class c_network_game_session;

bool __stdcall network_session_handle_player_add(
	c_network_game_session *session, long remote_index, const void *message_data);

#endif
