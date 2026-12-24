// @flags /O2 /Gr
/* NETWORK_SESSION_MANAGER_STATE.CPP: a global getter */

#include "base_definitions.h"
#include "globals.h"
#include "party_and_match_sessions.h"

// Returns the index of the session manager's state, or 0 before it is set up.
// @retail 0x592d0
dword network_session_manager_current_state(void)
{
	dword result = 0;
	if (g_527330.initialized)
	{
		result = g_527330.state;
	}
	return result;
}
