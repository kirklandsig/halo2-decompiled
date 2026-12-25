// @flags /O2 /Ob1 /Gr
/* Matchmaking uses the host's roster summary to check that every expected player has joined.
   The lookup returns null if the summary is missing or the session is outside live states 3 through 8. */

#include "base_definitions.h"
#include "network_session_records.h"

// The separate call from matchmaking_update_gathering matches the original's code.
// @retail 0x5b080
byte *c_network_game_session::get_roster_summary()
{
	byte *result = 0;

	if (state > 2 && state <= 8)
	{
		if (has_roster_summary)
		{
			result = roster_summary;
		}
	}

	return result;
}
