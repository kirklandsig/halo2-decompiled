// @flags /O2 /Gr
/* The menus check who leads the party and read the members and players of a session.
   The party leader and the machine hosting the session can be different members. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "globals.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "network_session_leader_query.h"

struct s_network_session_membership;

#define SESSION_STATE_IS_LIVE(state) ((state) > 2 && (state) <= 8)

PRIVATE __forceinline bool network_session_is_led_locally(const c_network_game_session *session)
{
	bool is_leader = false;
	long session_state = session->state;
	// The extra test for a nonzero state matches the original's code.
	if (session_state && SESSION_STATE_IS_LIVE(session_state))
		is_leader = session->local_member_index == session->leader_index;
	return is_leader;
}

// Leadership here always refers to the party, even while a match is in progress.
// @retail 0x592f0
bool network_session_manager_is_leader(void)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
		result = network_session_is_led_locally((const c_network_game_session *)g_session_lifecycle_state.session_a);
	return result;
}

// The returned block belongs to the session. The optional outputs give the local and host indices.
// @retail 0x5a680
s_network_session_membership *network_session_get_membership_block(c_network_game_session *session, long *local_member_index, long *host_member_index)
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
