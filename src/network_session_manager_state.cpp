// @flags /O2 /Gr
/* The lobby reads the session manager's current state to decide which actions are available.
   State 0 also covers the time before the manager starts. */

#include "base_definitions.h"
#include "globals.h"
#include "party_and_match_sessions.h"
#include "network_session_manager_state.h"

// @retail 0x592d0
dword network_session_manager_current_state(void)
{
	dword result = 0;
	if (g_session_lifecycle_state.initialized)
	{
		result = g_session_lifecycle_state.state;
	}
	return result;
}
