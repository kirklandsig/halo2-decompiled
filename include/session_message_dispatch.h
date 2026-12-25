/* The dispatcher receives messages from a network address or a connection's channel. */

#ifndef SESSION_MESSAGE_DISPATCH_H
#define SESSION_MESSAGE_DISPATCH_H

class c_network_game_session;
struct s_network_session_list;
struct s_session_id;

/* Only sessions that supply an ID through network_session_get_key can match. If the active round loses its
   session, network_session_manager_update flags it to end early. */
c_network_game_session *__fastcall network_session_manager_find_session(
	s_network_session_list *manager, const s_session_id *session_id);

#endif
