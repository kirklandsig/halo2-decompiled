/* These functions tell whether this machine leads the party and give the members and players of a session.
   The menus use the first. The session interface, matchmaking and the simulation watcher use the second. */

#ifndef NETWORK_SESSION_LEADER_QUERY_H
#define NETWORK_SESSION_LEADER_QUERY_H

struct s_network_session_membership;
class c_network_game_session;

/* Return true if the manager is running, the party is live and this machine leads it, even during a match. */
bool __fastcall network_session_manager_is_leader(void);

/* Return the session's roster of members and players. The roster belongs to the session.
   The optional outputs give the member indices of this machine and the host. */
s_network_session_membership *__fastcall network_session_get_membership_block(
	c_network_game_session *session, long *local_member_index, long *host_member_index);

#endif
