// @flags /O2 /Ob1 /arch:SSE /Gr /GL-
/* The menus use a single progress indicator for matchmaking and the start of a match. */

#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "network_session_records.h"
#include "session_states.h"
#include "party_and_match_sessions.h"

long matchmaking_get_stage(c_session_state_matchmaking *state);

// Stages 1 through 3 cover searching, gathering players and joining.
// In party modes 11 through 13, a live match with a round ID reports stage 4 even during registration.
// Stage 5 covers the start of the match. Zero means there is no stage to display.
// @retail 0x59570
long network_session_manager_matchmaking_stage(void)
{
	long result = 0;
	switch (g_session_lifecycle_state.state)
	{
	case 6: return matchmaking_get_stage(&g_session_lifecycle_state.state_matchmaking);
	case 7: result = 5; break;
	}
	return result;
}
