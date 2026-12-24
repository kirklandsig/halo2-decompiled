// @flags /O2 /Ob1 /arch:SSE /Gr /GL-
/* NETWORK_SESSION_MANAGER_STAGE.CPP: the session manager's state as the menus read it:
   the matchmaking state's own answer while matchmaking, 5 in the next
   state, 0 otherwise. */

#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "network_session_records.h"
#include "session_states.h"
#include "party_and_match_sessions.h"

long matchmaking_get_stage(c_session_state_matchmaking *state);

// Returns the matchmaking step for the menus, 5 while a match starts, 0 outside matchmaking.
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
