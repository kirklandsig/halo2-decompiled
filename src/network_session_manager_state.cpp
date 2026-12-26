// @flags /O2 /Gr
/* The lobby reads the session manager's current state to decide which actions are available. */

#include "base_definitions.h"
#include "globals.h"
#include "party_and_match_sessions.h"
#include "network_session_manager_state.h"

// @retail 0x592d0
dword network_session_manager_current_state(void)
{
	dword result = _session_manager_state_none; // also before the manager starts
	if (g_session_lifecycle_state.initialized)
	{
		result = g_session_lifecycle_state.state;
	}
	return result;
}
