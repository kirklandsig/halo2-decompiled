// @flags /O2 /Gr
// The game reads the host's settings while the session is live. Otherwise the queries report no end
// request, no map and no selected indices or game ID.

#include "base_definitions.h"
#include "network_session_records.h"

// Returns true if the session is live and the party leader has asked to end the game.
// @retail 0x5b040
byte c_network_game_session::has_end_request()
{
	byte result = FALSE;

	if (SESSION_STATE_IS_LIVE(state))
	{
		result = is_end_requested;
	}

	return result;
}

// Returns the index of the selected matchmaking playlist, called a hopper.
// Returns NONE if the session is not live or no playlist is selected.
// @retail 0x5b060
long c_network_game_session::get_hopper_index()
{
	long result = NONE;

	if (SESSION_STATE_IS_LIVE(state))
	{
		result = matchmaking_list_index;
	}

	return result;
}

// Returns the index of the member that relays voice for the others.
// Returns NONE if the session is not live or the host has selected no relay.
// @retail 0x5b0b0
long c_network_game_session::get_voice_relay_index()
{
	long result = NONE;

	if (SESSION_STATE_IS_LIVE(state))
	{
		result = voice_relay_index;
	}

	return result;
}

// Returns true if the session is live and has a map ID and a nonempty scenario path.
// On success, supplies the campaign ID, map ID and a pointer to the session's scenario path.
// Otherwise leaves all three outputs untouched.
// @retail 0x5b0d0
bool c_network_game_session::get_map_selection(long *campaign_id_out, long *map_id_out, byte **scenario_path_out)
{
	bool result = false;

	if (SESSION_STATE_IS_LIVE(state))
	{
		if (map_id != NONE && scenario_path_start)
		{
			*campaign_id_out = campaign_id;
			*map_id_out = map_id;
			*scenario_path_out = &scenario_path_start;
			result = true;
		}
	}

	return result;
}

/* Returns the game ID for a live session or NONE otherwise.
   The two halves of the game ID travel as one 64-bit result to match the original's code. */
// @retail 0x5b120
__int64 c_network_game_session::get_game_id()
{
	__int64 result = NONE;

	if (SESSION_STATE_IS_LIVE(state))
		result = game_id;

	return result;
}
