/* The menus check who leads the party and read the members and players of a session. */

#ifndef NETWORK_SESSION_LEADER_QUERY_H
#define NETWORK_SESSION_LEADER_QUERY_H

struct s_network_session_membership;
class c_network_game_session;

/* Leadership here always refers to the party, even while a match is in progress. */
bool __fastcall network_session_manager_is_leader(void);

/* The returned block belongs to the session. The optional outputs give the local and host indices. */
s_network_session_membership *__fastcall network_session_get_membership_block(
	c_network_game_session *session, long *local_member_index, long *host_member_index);

#endif
