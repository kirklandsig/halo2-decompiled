// @flags /O2 /Ob1 /arch:SSE /Gr /GL-
/* The menus use a single progress indicator for matchmaking and the start of a match. */

#include "session_states.h"
#include "party_and_match_sessions.h"
#include "network_session_manager_stage.h"

// The menu shows one last step while the match starts.
// @retail 0x59570
long network_session_manager_matchmaking_stage(void)
{
	long result = _matchmaking_step_none;
	switch (g_session_lifecycle_state.state)
	{
	case _session_manager_state_matchmaking:
		return matchmaking_get_stage(&g_session_lifecycle_state.state_matchmaking);
	case _session_manager_state_start_match:
		result = _matchmaking_step_starting;
		break;
	}
	return result;
}
