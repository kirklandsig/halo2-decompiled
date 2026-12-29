// @flags /O2 /Ob1 /Gr
/* Three questions about a game session: whether this machine hosts it, whether it leads it and whether the
   session is live. The host applies changes to the roster and settings. The leader chooses the settings
   and sends requests to the host if another machine hosts the session.
   Also the constructor of the session manager, which only calls those of its states and its client. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "network_session_state_queries.h"
#include "session_states.h"
#include "party_and_match_sessions.h"

// Tells whether this machine hosts the session, also while it disbands the session or changes hosts.
// @retail 0x58d20
inline bool c_network_game_session::is_session_host()
{
	bool result = false;
	long session_state = state;
	if (SESSION_STATE_IS_HOSTING(session_state))
	{
		result = true;
	}
	else
	{
		/* The original stores the state here without using it. */
		volatile long unused = session_state;
	}
	return result;
}

// Tells whether the session is live and this machine is its leader.
// @retail 0x58d50
inline bool network_session_local_is_leader(c_network_game_session *session)
{
	bool result = false;
	if (SESSION_STATE_IS_LIVE(session->state))
	{
		result = session->local_member_index == session->leader_index;
	}
	return result;
}

// Tells whether the session is live (SESSION_STATE_IS_LIVE), with this machine in it as host or as member.
// This is true in six states, not only in _network_session_state_established. Hosting, leaving, disbanding and both
// states of a change of host count too. Joining and a host election do not.
// @retail 0x58d70
inline bool network_session_is_live(c_network_game_session *session)
{
	if (SESSION_STATE_IS_LIVE(session->state))
	{
		return true;
	}
	return false;
}

/* Constructs the session manager; its states and its client have constructors of their own. */
// @retail 0x58e70
s_session_states::s_session_states()
{
}
