// @flags /O2 /Ob1 /Gr
/* Matchmaking uses the host's roster summary to check that every expected player has joined.
   The lookup returns null if the summary is missing or the session is not live. */

#include "base_definitions.h"
#include "network_session_records.h"

// Returns the roster summary if the session is live and has one, or null otherwise.
// Matchmaking calls this separately. Other callers use session_get_roster_summary in session_states.h.
// @retail 0x5b080
byte *c_network_game_session::get_roster_summary()
{
	byte *result = 0;

	if (SESSION_STATE_IS_LIVE(state))
	{
		if (has_roster_summary)
		{
			result = roster_summary;
		}
	}

	return result;
}
