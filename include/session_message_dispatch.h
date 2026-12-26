/* The message dispatcher looks up the local session named in an incoming message. */

#ifndef SESSION_MESSAGE_DISPATCH_H
#define SESSION_MESSAGE_DISPATCH_H

class c_network_game_session;
struct s_network_session_list;
struct s_session_id;

/* Returns the first session with a matching ID, or NULL. Skips empty slots and sessions
   that cannot supply an ID through network_session_get_key. */
c_network_game_session *__fastcall network_session_manager_find_session(
	s_network_session_list *manager, const s_session_id *session_id);

#endif
