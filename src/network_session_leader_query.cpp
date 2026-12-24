// @flags /O2 /Gr
/* NETWORK_SESSION_LEADER_QUERY.CPP: the current and the other session (the session
   manager's session_a and session_b) as the menus query them (outside region, decompiled
   by lane H because its menus call these with register arguments) */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "globals.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"

struct s_network_session_membership;

#define SESSION_STATE_IS_LIVE(state) ((state) > 2 && (state) <= 8)

PRIVATE __forceinline bool network_session_is_led_locally(const c_network_game_session *arg_0)
{
	bool local_0 = false;
	long local_1 = arg_0->state;
	if (local_1 && SESSION_STATE_IS_LIVE(local_1))
		local_0 = arg_0->current_member == arg_0->leader_index;
	return local_0;
}

// Tells whether this machine leads the party's session.
// @retail 0x592f0
bool network_session_manager_is_leader(void)
{
	bool result = false;
	if (g_session_lifecycle_state.initialized)
		result = network_session_is_led_locally((const c_network_game_session *)g_session_lifecycle_state.session_a);
	return result;
}

// Returns the session's members and players, with the indices of this machine and of the host.
// @retail 0x5a680
s_network_session_membership *network_session_get_membership_block(c_network_game_session *session, long *current_member, long *member_index)
{
	if (current_member)
	{
		*current_member = session->current_member;
	}
	if (member_index)
	{
		*member_index = session->member_index;
	}
	return (s_network_session_membership *)&session->membership_version;
}
