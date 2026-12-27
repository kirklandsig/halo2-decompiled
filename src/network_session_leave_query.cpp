// @flags /O2 /Ob0 /Gr
// The session manager checks for a pending departure before starting another leave request.

#include "network_session_records.h"
#include "network_session_leave_query.h"

// Tells whether this machine has begun to leave the session. During a host handoff or transition,
// the host counts as leaving only if it plans to leave after the change of host.
// @retail 0x58d90
inline bool network_session_has_begun_leaving(c_network_game_session *session)
{
	bool result = false;
	switch (session->state)
	{
	case _network_session_state_leaving_join:
		result = true;
		break;
	case _network_session_state_established:
		break;
	case _network_session_state_leaving:
		result = true;
		break;
	case _network_session_state_hosting:
		break;
	case _network_session_state_disbanding:
		result = true;
		break;
	case _network_session_state_host_handoff:
		result = session->is_leaving_after_handoff;
		break;
	case _network_session_state_host_transition:
		result = session->is_leaving_after_handoff;
		break;
	}
	return result;
}
