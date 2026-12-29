// @flags /O2 /Gr
/* These functions tell whether this machine leads the party and give the members and players of a session.
   The menus use the first. The session interface, matchmaking and the simulation watcher use the second.
   The party leader and the machine hosting the session can be different members. */

#include "base_definitions.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "network_session_leader_query.h"

PRIVATE __forceinline bool network_session_is_led_locally(const c_network_game_session *session)
{
	bool is_leader = false;
	long session_state = session->state;
	// The extra test for a nonzero state matches the original's code.
	if (session_state && SESSION_STATE_IS_LIVE(session_state))
		is_leader = session->local_member_index == session->leader_index;
	return is_leader;
}

// Returns true if the session manager is running and this machine leads a live party.
// The test uses the party even while a match is in progress.
// @retail 0x592f0
bool network_session_manager_is_leader(void)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
		result = network_session_is_led_locally((const c_network_game_session *)g_session_lifecycle_state.party_session);
	return result;
}

// Returns the session's roster of members and players, which starts at membership_version in its record.
// The roster belongs to the session.
// The optional outputs give the member indices of this machine and the host.
// @retail 0x5a680
s_network_session_membership *network_session_get_membership_block(c_network_game_session *session,
	long *local_member_index, long *host_member_index)
{
	if (local_member_index)
	{
		*local_member_index = session->local_member_index;
	}
	if (host_member_index)
	{
		*host_member_index = session->host_member_index;
	}
	return (s_network_session_membership *)&session->membership_version;
}
