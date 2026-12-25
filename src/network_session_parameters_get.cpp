// @flags /O2 /Gr
// The game reads the host's settings while the session is live (states 3 through 8).
// Outside those states the queries report no end request, no map and no selected indices or game ID.

#include "base_definitions.h"
#include "network_session_records.h"

// The game checks this flag for an end request from the party leader.
// @retail 0x5b040
byte c_network_game_session::has_end_request()
{
	byte result = 0;

	if (state > 2 && state <= 8)
	{
		result = is_end_requested;
	}

	return result;
}

// The matchmaking list index selects the playlist for the game. NONE means no selection.
// @retail 0x5b060
long c_network_game_session::get_hopper_index()
{
	long result = NONE;

	if (state > 2 && state <= 8)
	{
		result = matchmaking_list_index;
	}

	return result;
}

// The voice relay is a member index, or NONE when the host has selected no relay.
// @retail 0x5b0b0
long c_network_game_session::get_voice_relay_index()
{
	long result = NONE;

	if (state > 2 && state <= 8)
	{
		result = voice_relay_index;
	}

	return result;
}

// On success the caller gets the campaign ID, map ID and a pointer to the session's scenario path.
// A missing map ID or empty path leaves all three outputs untouched.
// @retail 0x5b0d0
bool c_network_game_session::get_map_selection(long *a, long *b, byte **c)
{
	bool result = false;

	if (state > 2 && state <= 8)
	{
		if (map_id != NONE && scenario_path_start)
		{
			*a = campaign_id;
			*b = map_id;
			*c = &scenario_path_start;
			result = true;
		}
	}

	return result;
}

/* The two halves of the game ID travel as one 64-bit result to match the original's code. */
// @retail 0x5b120
__int64 c_network_game_session::get_game_id()
{
	__int64 values = NONE;

	if (state > 2 && state <= 8)
		values = value4da0_pair;

	return values;
}
